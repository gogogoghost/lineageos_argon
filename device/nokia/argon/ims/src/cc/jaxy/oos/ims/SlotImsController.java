package cc.jaxy.oos.ims;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Message;
import android.os.RemoteException;
import android.os.SystemProperties;
import android.telephony.ServiceState;
import android.telephony.SubscriptionManager;
import android.telephony.TelephonyManager;
import android.telephony.ims.feature.ImsFeature;
import android.telephony.ims.stub.ImsConfigImplBase;
import android.util.Log;
import android.util.SparseArray;

import com.android.ims.ImsCallProfile;
import com.android.ims.ImsConfig;
import com.android.ims.ImsConfigListener;
import com.android.ims.ImsManager;
import com.android.ims.ImsReasonInfo;
import com.android.ims.ImsServiceClass;
import com.android.ims.ImsStreamMediaProfile;
import com.android.ims.internal.IImsCallSession;
import com.android.ims.internal.IImsCallSessionListener;
import com.android.ims.internal.IImsConfig;
import com.android.ims.internal.IImsRegistrationListener;
import com.android.internal.telephony.TelephonyIntents;

import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Single per-slot controller owning the /dev/socket/qmux_radio/rild_ims{slotId} socket,
 * IMS registration & VoLTE capability state, and active/pending VoLTE call sessions.
 * Shared across MMTEL and EMERGENCY_MMTEL features for the same SIM slot.
 */
final class SlotImsController implements QcrilImsSocket.Listener {
    private static final String TAG = "SlotImsController";

    interface FeatureStateObserver {
        void onFeatureStateChanged(int state);
    }

    private final Context mContext;
    private final int mSlotId;
    private final int mServiceId;
    private final HandlerThread mThread;
    private final Handler mHandler;
    private final QcrilImsSocket mSocket;

    private final CopyOnWriteArrayList<FeatureStateObserver> mStateObservers = new CopyOnWriteArrayList<>();
    private final CopyOnWriteArrayList<IImsRegistrationListener> mRegListeners = new CopyOnWriteArrayList<>();
    private final AtomicInteger mTempCallSeq = new AtomicInteger(1000);

    private volatile int mFeatureState = ImsFeature.STATE_INITIALIZING;
    private volatile PendingIntent mIncomingCallIntent;
    private volatile boolean mOpened;

    // Registration & service capability state (mutated only on mHandler)
    private int mRegState = ImsProto.REG_NOT_REGISTERED;
    private int mRegRadioTech = ServiceState.RIL_RADIO_TECHNOLOGY_LTE;
    private boolean mHasSrvStatus;
    private boolean mVolteEnabled;
    private int mLastBroadcastRegState = -1;
    private boolean mLastBroadcastVolte;
    private int mLastBroadcastRat = -1;
    private int mDesiredVolteStatus = -1;
    private int mDesiredImsState = -1;
    private int mRegRefreshAttempts;
    private final Runnable mRegRefreshRunnable = this::queryRegistrationAndServiceStatus;
    private final BroadcastReceiver mDdsReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            final String action = intent != null ? intent.getAction() : null;
            final boolean inService = !TelephonyIntents.ACTION_SERVICE_STATE_CHANGED.equals(action)
                    || isIntentInService(intent);
            mHandler.post(() -> {
                if (isImsOwnerSlot()) {
                    if (TelephonyIntents.ACTION_SERVICE_STATE_CHANGED.equals(action)) {
                        if (!inService) {
                            mHandler.removeCallbacks(mRegRefreshRunnable);
                            return;
                        }
                        if (mRegState != ImsProto.REG_REGISTERED || !mVolteEnabled) {
                            mRegRefreshAttempts = 0;
                            queryRegistrationAndServiceStatus();
                        }
                        return;
                    }
                    applyDesiredImsConfig();
                    queryRegistrationAndServiceStatus();
                } else {
                    mRegState = ImsProto.REG_NOT_REGISTERED;
                    mVolteEnabled = false;
                    mHandler.removeCallbacks(mRegRefreshRunnable);
                    broadcastRegistrationState(false);
                }
            });
        }

        private boolean isIntentInService(Intent intent) {
            if (intent == null || intent.getExtras() == null) return false;
            try {
                ServiceState ss = ServiceState.newFromBundle(intent.getExtras());
                return ss.getState() == ServiceState.STATE_IN_SERVICE
                        || ss.getDataRegState() == ServiceState.STATE_IN_SERVICE;
            } catch (Throwable t) {
                return false;
            }
        }
    };

    /**
     * MSM8905 runs a single shared modem IMS engine bound to the active LTE/data SIM.
     * In single-SIM mode, whichever slot has SIM_STATE_READY owns IMS.
     * In dual-SIM mode (both slots ready), only the default data slot owns IMS.
     */
    private boolean isImsOwnerSlot() {
        TelephonyManager tm = (TelephonyManager) mContext.getSystemService(Context.TELEPHONY_SERVICE);
        if (tm == null || tm.getSimState(mSlotId) != TelephonyManager.SIM_STATE_READY) {
            return false;
        }
        int phoneCount = tm.getPhoneCount();
        if (phoneCount <= 1) return true;
        int readyCount = 0;
        for (int i = 0; i < phoneCount; i++) {
            if (tm.getSimState(i) == TelephonyManager.SIM_STATE_READY) {
                readyCount++;
            }
        }
        if (readyCount <= 1) return true;
        int ddsSubId = SubscriptionManager.getDefaultDataSubscriptionId();
        int ddsSlot = SubscriptionManager.getSlotIndex(ddsSubId);
        if (ddsSlot >= 0 && ddsSlot < phoneCount) {
            return ddsSlot == mSlotId;
        }
        return mSlotId == 0;
    }

    // Call tracking (mutated only on mHandler)
    private QcrilImsCallSession mPendingMoSession;
    private final SparseArray<QcrilImsCallSession> mSessionsByIndex = new SparseArray<>();
    private final Map<String, QcrilImsCallSession> mPendingIncoming = new HashMap<>();
    private boolean mCallPollInFlight;
    private boolean mCallPollQueued;

    private final ImsConfigImplBase mConfigImpl = new ImsConfigImplBase() {
        @Override
        public int getProvisionedValue(int item) {
            if (item == ImsConfig.ConfigConstants.VLT_SETTING_ENABLED) {
                return ImsConfig.FeatureValueConstants.ON;
            }
            if (item == ImsConfig.ConfigConstants.LVC_SETTING_ENABLED
                    || item == ImsConfig.ConfigConstants.VOICE_OVER_WIFI_SETTING_ENABLED) {
                return ImsConfig.FeatureValueConstants.OFF;
            }
            return ImsConfig.FeatureValueConstants.OFF;
        }

        @Override
        public int setProvisionedValue(int item, int value) {
            return ImsConfig.OperationStatusConstants.SUCCESS;
        }

        @Override
        public void getFeatureValue(int feature, int network, ImsConfigListener listener) {
            if (listener == null) return;
            int val = (feature == ImsConfig.FeatureConstants.FEATURE_TYPE_VOICE_OVER_LTE)
                    ? ImsConfig.FeatureValueConstants.ON
                    : ImsConfig.FeatureValueConstants.OFF;
            try {
                listener.onGetFeatureResponse(feature, network, val,
                        ImsConfig.OperationStatusConstants.SUCCESS);
            } catch (RemoteException ignored) {
            }
        }

        @Override
        public void setFeatureValue(int feature, int network, int value, ImsConfigListener listener) {
            if (feature == ImsConfig.FeatureConstants.FEATURE_TYPE_VOICE_OVER_LTE) {
                int status = (value == ImsConfig.FeatureValueConstants.ON)
                        ? ImsProto.STATUS_ENABLED
                        : ImsProto.STATUS_DISABLED;
                mHandler.post(() -> {
                    mDesiredVolteStatus = status;
                    if (!isImsOwnerSlot()) {
                        Log.d(TAG, "[slot" + mSlotId + "] setFeatureValue ignored: not IMS owner slot");
                        return;
                    }
                    Log.i(TAG, "[slot" + mSlotId + "] setFeatureValue(VoLTE, LTE) -> status=" + status);
                    if (!mSocket.isConnected()) return;
                    mSocket.sendRequest(ImsProto.MSG_ID_SET_SERVICE_STATUS,
                            ImsProto.encodeSetServiceStatus(
                                    ImsProto.CALL_TYPE_VOICE, ImsProto.RADIO_TECH_LTE, status),
                            (err, payload) -> {
                                Log.i(TAG, "[slot" + mSlotId + "] SET_SERVICE_STATUS(VoLTE) resp err=" + err);
                                queryRegistrationAndServiceStatus();
                            });
                });
            }
            if (listener == null) return;
            try {
                listener.onSetFeatureResponse(feature, network, value,
                        ImsConfig.OperationStatusConstants.SUCCESS);
            } catch (RemoteException ignored) {
            }
        }

        @Override
        public boolean getVolteProvisioned() {
            return true;
        }
    };

    SlotImsController(Context context, int slotId) {
        mContext = context;
        mSlotId = slotId;
        mServiceId = slotId + 1;
        mThread = new HandlerThread("QcrilIms-slot" + slotId);
        mThread.start();
        mHandler = new Handler(mThread.getLooper());
        mSocket = new QcrilImsSocket(slotId, mHandler, this);
        IntentFilter filter = new IntentFilter(TelephonyIntents.ACTION_DEFAULT_DATA_SUBSCRIPTION_CHANGED);
        filter.addAction(TelephonyIntents.ACTION_SERVICE_STATE_CHANGED);
        mContext.registerReceiver(mDdsReceiver, filter);
        mSocket.start();
    }

    void addStateObserver(FeatureStateObserver obs) {
        mStateObservers.addIfAbsent(obs);
        obs.onFeatureStateChanged(mFeatureState);
    }

    void removeStateObserver(FeatureStateObserver obs) {
        mStateObservers.remove(obs);
    }

    int getFeatureState() {
        return mFeatureState;
    }

    int startSession(PendingIntent incomingCallIntent, IImsRegistrationListener listener) {
        Log.i(TAG, "[slot" + mSlotId + "] startSession serviceId=" + mServiceId);
        mIncomingCallIntent = incomingCallIntent;
        mOpened = true;
        if (listener != null) {
            addRegistrationListener(listener);
        }
        mHandler.post(this::queryRegistrationAndServiceStatus);
        return mServiceId;
    }

    void endSession(int sessionId) {
        Log.i(TAG, "[slot" + mSlotId + "] endSession sessionId=" + sessionId);
        mOpened = false;
        mIncomingCallIntent = null;
    }

    boolean isOpened() {
        return mOpened;
    }

    boolean isConnected(int callSessionType, int callType) {
        return mRegState == ImsProto.REG_REGISTERED && mVolteEnabled;
    }

    int getRegRadioTech() {
        return mRegRadioTech > 0 ? mRegRadioTech : ServiceState.RIL_RADIO_TECHNOLOGY_LTE;
    }

    void addRegistrationListener(IImsRegistrationListener listener) {
        if (listener == null) return;
        for (IImsRegistrationListener existing : mRegListeners) {
            if (existing.asBinder() == listener.asBinder()) {
                mHandler.post(() -> replayRegistrationToListener(listener));
                return;
            }
        }
        mRegListeners.add(listener);
        mHandler.post(() -> replayRegistrationToListener(listener));
    }

    void removeRegistrationListener(IImsRegistrationListener listener) {
        if (listener == null) return;
        for (IImsRegistrationListener existing : mRegListeners) {
            if (existing.asBinder() == listener.asBinder()) {
                mRegListeners.remove(existing);
            }
        }
    }

    ImsCallProfile createCallProfile(int sessionId, int callSessionType, int callType) {
        ImsCallProfile profile = new ImsCallProfile(callSessionType, callType);
        profile.mMediaProfile = new ImsStreamMediaProfile(
                ImsStreamMediaProfile.AUDIO_QUALITY_AMR_WB,
                ImsStreamMediaProfile.DIRECTION_SEND_RECEIVE,
                ImsStreamMediaProfile.VIDEO_QUALITY_NONE,
                ImsStreamMediaProfile.DIRECTION_INVALID);
        profile.setCallExtra(ImsCallProfile.EXTRA_CALL_RAT_TYPE,
                String.valueOf(getRegRadioTech()));
        return profile;
    }

    IImsCallSession createCallSession(int sessionId, ImsCallProfile profile,
            IImsCallSessionListener listener) {
        String tempId = "mo-" + mTempCallSeq.getAndIncrement();
        return new QcrilImsCallSession(this, tempId, profile, listener);
    }

    IImsCallSession getPendingCallSession(int sessionId, String callId) {
        synchronized (mPendingIncoming) {
            QcrilImsCallSession s = mPendingIncoming.remove(callId);
            if (s != null) return s;
        }
        try {
            int idx = Integer.parseInt(callId);
            synchronized (mSessionsByIndex) {
                return mSessionsByIndex.get(idx);
            }
        } catch (NumberFormatException ignored) {
            return null;
        }
    }

    IImsConfig getConfigInterface() {
        return mConfigImpl;
    }

    void turnOnIms() {
        mHandler.post(() -> {
            mDesiredImsState = ImsProto.REG_REGISTERED;
            if (mDesiredVolteStatus < 0) {
                mDesiredVolteStatus = ImsProto.STATUS_ENABLED;
            }
            if (!isImsOwnerSlot()) {
                Log.d(TAG, "[slot" + mSlotId + "] turnOnIms deferred: not IMS owner slot");
                return;
            }
            Log.i(TAG, "[slot" + mSlotId + "] turnOnIms");
            if (!mSocket.isConnected()) return;
            applyDesiredImsConfig();
        });
    }

    void turnOffIms() {
        mHandler.post(() -> {
            mDesiredImsState = ImsProto.REG_NOT_REGISTERED;
            if (!isImsOwnerSlot()) {
                Log.d(TAG, "[slot" + mSlotId + "] turnOffIms ignored: not IMS owner slot");
                return;
            }
            Log.i(TAG, "[slot" + mSlotId + "] turnOffIms");
            if (!mSocket.isConnected()) return;
            mSocket.sendRequest(ImsProto.MSG_ID_REG_STATE_CHANGE,
                    ImsProto.encodeRegState(ImsProto.REG_NOT_REGISTERED), null);
        });
    }

    private void applyDesiredImsConfig() {
        if (!isImsOwnerSlot()) return;
        if (mDesiredVolteStatus >= 0) {
            final int st = mDesiredVolteStatus;
            mSocket.sendRequest(ImsProto.MSG_ID_SET_SERVICE_STATUS,
                    ImsProto.encodeSetServiceStatus(
                            ImsProto.CALL_TYPE_VOICE, ImsProto.RADIO_TECH_LTE, st),
                    (err, payload) -> Log.i(TAG, "[slot" + mSlotId
                            + "] applyDesired SET_SERVICE_STATUS(" + st + ") err=" + err));
        }
        if (mDesiredImsState >= 0) {
            final int reg = mDesiredImsState;
            mSocket.sendRequest(ImsProto.MSG_ID_REG_STATE_CHANGE,
                    ImsProto.encodeRegState(reg),
                    (err, payload) -> {
                        Log.i(TAG, "[slot" + mSlotId + "] applyDesired REG_STATE_CHANGE(" + reg + ") err=" + err);
                        queryRegistrationAndServiceStatus();
                    });
        }
    }

    void shutdown() {
        try {
            mContext.unregisterReceiver(mDdsReceiver);
        } catch (IllegalArgumentException ignored) {
        }
        mSocket.stop();
        mThread.quitSafely();
    }

    // ---- Call operations initiated by QcrilImsCallSession ----

    void dial(QcrilImsCallSession session, String callee, int clir, int presentation) {
        mHandler.post(() -> {
            mPendingMoSession = session;
            ImsCallProfile prof = session.getCallProfile();
            int domain = (prof != null && prof.mServiceType == ImsCallProfile.SERVICE_TYPE_EMERGENCY)
                    ? ImsProto.CALL_DOMAIN_AUTOMATIC
                    : ImsProto.CALL_DOMAIN_PS;
            byte[] payload = ImsProto.encodeDial(
                    callee, clir, ImsProto.CALL_TYPE_VOICE, domain, presentation);
            mSocket.sendRequest(ImsProto.MSG_ID_DIAL, payload, (error, resp) -> {
                Log.i(TAG, "[slot" + mSlotId + "] DIAL resp error=" + error);
                if (error != ImsProto.E_SUCCESS) {
                    if (mPendingMoSession == session) {
                        mPendingMoSession = null;
                    }
                    session.onDialFailed(error);
                } else {
                    pollCurrentCalls();
                }
            });
        });
    }

    void answer(QcrilImsCallSession session) {
        mHandler.post(() -> {
            byte[] payload = ImsProto.encodeAnswer(
                    ImsProto.CALL_TYPE_VOICE, ImsProto.IP_PRESENTATION_DEFAULT);
            mSocket.sendRequest(ImsProto.MSG_ID_ANSWER, payload, (error, resp) -> {
                Log.i(TAG, "[slot" + mSlotId + "] ANSWER resp error=" + error);
                pollCurrentCalls();
            });
        });
    }

    void hangup(QcrilImsCallSession session, int reason) {
        mHandler.post(() -> {
            int idx = session.getConnIndex();
            if (idx < 0) {
                // Hung up before modem assigned a call index; poll and clear pending MO
                if (mPendingMoSession == session) {
                    mPendingMoSession = null;
                }
                session.notifyTerminated(0, "Local hangup before index");
                pollCurrentCalls();
                return;
            }
            int failCause = (reason == ImsReasonInfo.CODE_USER_DECLINE) ? 21 /* CALL_REJECTED */ : 16;
            byte[] payload = ImsProto.encodeHangup(idx, session.isMultiparty(), failCause);
            mSocket.sendRequest(ImsProto.MSG_ID_HANGUP, payload, (error, resp) -> {
                Log.i(TAG, "[slot" + mSlotId + "] HANGUP(idx=" + idx + ") resp error=" + error);
                if (error != ImsProto.E_SUCCESS) {
                    synchronized (mSessionsByIndex) {
                        if (mSessionsByIndex.get(idx) == session) {
                            mSessionsByIndex.remove(idx);
                        }
                    }
                    session.forceNotifyTerminated(0, "Hangup failed err=" + error);
                }
                pollCurrentCalls();
            });
        });
    }

    void hold(QcrilImsCallSession session) {
        mHandler.post(() -> {
            int idx = session.getConnIndex();
            if (idx < 0) {
                session.onHoldFailed(-1);
                return;
            }
            mSocket.sendRequest(ImsProto.MSG_ID_HOLD, ImsProto.encodeHoldOrResume(idx), (err, resp) -> {
                Log.i(TAG, "[slot" + mSlotId + "] HOLD resp error=" + err);
                if (err != ImsProto.E_SUCCESS) {
                    // Fallback to SWITCH_WAITING_OR_HOLDING_AND_ACTIVE
                    mSocket.sendRequest(ImsProto.MSG_ID_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE,
                            ImsProto.encodeSwitchCalls(ImsProto.CALL_TYPE_VOICE), (err2, resp2) -> {
                                if (err2 != ImsProto.E_SUCCESS) {
                                    session.onHoldFailed(err2);
                                } else {
                                    pollCurrentCalls();
                                }
                            });
                } else {
                    pollCurrentCalls();
                }
            });
        });
    }

    void resume(QcrilImsCallSession session) {
        mHandler.post(() -> {
            int idx = session.getConnIndex();
            if (idx < 0) {
                session.onResumeFailed(-1);
                return;
            }
            mSocket.sendRequest(ImsProto.MSG_ID_RESUME, ImsProto.encodeHoldOrResume(idx), (err, resp) -> {
                Log.i(TAG, "[slot" + mSlotId + "] RESUME resp error=" + err);
                if (err != ImsProto.E_SUCCESS) {
                    mSocket.sendRequest(ImsProto.MSG_ID_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE,
                            ImsProto.encodeSwitchCalls(ImsProto.CALL_TYPE_VOICE), (err2, resp2) -> {
                                if (err2 != ImsProto.E_SUCCESS) {
                                    session.onResumeFailed(err2);
                                } else {
                                    pollCurrentCalls();
                                }
                            });
                } else {
                    pollCurrentCalls();
                }
            });
        });
    }

    void sendDtmf(char c, Message result) {
        mHandler.post(() -> mSocket.sendRequest(ImsProto.MSG_ID_DTMF,
                ImsProto.encodeDtmf(String.valueOf(c)), (err, resp) -> {
                    if (result != null) {
                        result.sendToTarget();
                    }
                }));
    }

    void startDtmf(char c) {
        mHandler.post(() -> mSocket.sendRequest(ImsProto.MSG_ID_DTMF_START,
                ImsProto.encodeDtmf(String.valueOf(c)), null));
    }

    void stopDtmf() {
        mHandler.post(() -> mSocket.sendRequest(ImsProto.MSG_ID_DTMF_STOP, null, null));
    }

    void onSessionClosed(QcrilImsCallSession session) {
        mHandler.post(() -> {
            if (mPendingMoSession == session) {
                mPendingMoSession = null;
            }
            int idx = session.getConnIndex();
            if (idx >= 0) {
                synchronized (mSessionsByIndex) {
                    if (mSessionsByIndex.get(idx) == session) {
                        mSessionsByIndex.remove(idx);
                    }
                }
            }
        });
    }

    // ---- QcrilImsSocket.Listener (always called on mHandler thread) ----

    @Override
    public void onSocketConnected() {
        Log.i(TAG, "[slot" + mSlotId + "] QCRIL IMS socket connected -> STATE_READY");
        setFeatureState(ImsFeature.STATE_READY);
        if (!isImsOwnerSlot()) {
            return;
        }
        applyDesiredImsConfig();
        queryRegistrationAndServiceStatus();
        pollCurrentCalls();
    }

    @Override
    public void onSocketDisconnected() {
        Log.w(TAG, "[slot" + mSlotId + "] QCRIL IMS socket disconnected");
        mRegState = ImsProto.REG_NOT_REGISTERED;
        mVolteEnabled = false;
        mHasSrvStatus = false;
        broadcastRegistrationState(true);
        terminateAllActiveCalls("IMS socket disconnected");
    }

    @Override
    public void onUnsolicited(int msgId, byte[] payload) {
        switch (msgId) {
            case ImsProto.MSG_ID_UNSOL_NETWORK_STATE_CHANGED:
                if (!isImsOwnerSlot()) {
                    break;
                }
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_NETWORK_STATE_CHANGED len=" + payload.length);
                if (payload.length > 0) {
                    ImsProto.Registration reg = ImsProto.decodeRegistration(payload, 0, payload.length);
                    if (reg.hasState) {
                        applyRegistration(reg);
                    }
                }
                queryRegistrationAndServiceStatus();
                break;

            case ImsProto.MSG_ID_UNSOL_SRV_STATUS_UPDATE:
                if (!isImsOwnerSlot()) {
                    break;
                }
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_SRV_STATUS_UPDATE len=" + payload.length);
                if (payload.length > 0) {
                    applySrvStatusList(ImsProto.decodeSrvStatusList(payload, 0, payload.length));
                }
                break;

            case ImsProto.MSG_ID_UNSOL_CALL_STATE_CHANGED:
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_CALL_STATE_CHANGED len=" + payload.length);
                if (payload.length > 0) {
                    List<ImsProto.CallInfo> calls = ImsProto.decodeCallList(payload, 0, payload.length);
                    if (!calls.isEmpty()) {
                        reconcileCalls(calls);
                        break;
                    }
                }
                pollCurrentCalls();
                break;

            case ImsProto.MSG_ID_UNSOL_CALL_RING:
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_CALL_RING");
                pollCurrentCalls();
                break;

            case ImsProto.MSG_ID_UNSOL_RINGBACK_TONE: {
                int flag = ImsProto.decodeRingBackTone(payload, 0, payload.length);
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_RINGBACK_TONE flag=" + flag);
                boolean playLocal = (flag == 1);
                if (mPendingMoSession != null) {
                    mPendingMoSession.onRingbackTone(playLocal);
                }
                synchronized (mSessionsByIndex) {
                    for (int i = 0; i < mSessionsByIndex.size(); i++) {
                        QcrilImsCallSession s = mSessionsByIndex.valueAt(i);
                        if (!s.isMt()) {
                            s.onRingbackTone(playLocal);
                        }
                    }
                }
                break;
            }

            case ImsProto.MSG_ID_UNSOL_RADIO_STATE_CHANGED:
                Log.i(TAG, "[slot" + mSlotId + "] UNSOL_RADIO_STATE_CHANGED len=" + payload.length);
                queryRegistrationAndServiceStatus();
                break;

            default:
                Log.d(TAG, "[slot" + mSlotId + "] Unhandled UNSOL msgId=" + msgId + " len=" + payload.length);
                break;
        }
    }

    // ---- Internal state machine (mHandler thread) ----

    private void setFeatureState(int state) {
        if (mFeatureState == state) return;
        mFeatureState = state;
        for (FeatureStateObserver obs : mStateObservers) {
            obs.onFeatureStateChanged(state);
        }
    }

    private void queryRegistrationAndServiceStatus() {
        if (!mSocket.isConnected()) return;
        mSocket.sendRequest(ImsProto.MSG_ID_IMS_REGISTRATION_STATE, null, (err, payload) -> {
            if (err == ImsProto.E_SUCCESS && payload.length > 0) {
                ImsProto.Registration reg = ImsProto.decodeRegistration(payload, 0, payload.length);
                Log.i(TAG, "[slot" + mSlotId + "] REG_STATE RESP state=" + reg.state
                        + " rat=" + reg.radioTech + " errCode=" + reg.errorCode
                        + (reg.errorMessage != null ? " errMsg=" + reg.errorMessage : ""));
                applyRegistration(reg);
            } else {
                Log.d(TAG, "[slot" + mSlotId + "] REG_STATE RESP err=" + err + " len=" + payload.length);
            }
        });
        mSocket.sendRequest(ImsProto.MSG_ID_QUERY_SERVICE_STATUS, null, (err, payload) -> {
            if (err == ImsProto.E_SUCCESS && payload.length > 0) {
                List<ImsProto.SrvInfo> list = ImsProto.decodeSrvStatusList(payload, 0, payload.length);
                Log.i(TAG, "[slot" + mSlotId + "] SRV_STATUS RESP entries=" + list.size());
                applySrvStatusList(list);
            } else {
                Log.d(TAG, "[slot" + mSlotId + "] SRV_STATUS RESP err=" + err + " len=" + payload.length);
            }
        });
    }

    private void applyRegistration(ImsProto.Registration reg) {
        if (!isImsOwnerSlot()) {
            mRegState = ImsProto.REG_NOT_REGISTERED;
            mVolteEnabled = false;
            mHandler.removeCallbacks(mRegRefreshRunnable);
            broadcastRegistrationState(false);
            return;
        }
        if (reg.hasState) {
            mRegState = reg.state;
        }
        if (reg.hasRadioTech && reg.radioTech > 0) {
            mRegRadioTech = reg.radioTech;
        } else if (mRegState == ImsProto.REG_REGISTERED) {
            mRegRadioTech = ServiceState.RIL_RADIO_TECHNOLOGY_LTE;
        }
        if (mRegState == ImsProto.REG_REGISTERED) {
            mRegRefreshAttempts = 0;
            mHandler.removeCallbacks(mRegRefreshRunnable);
            if (!mHasSrvStatus) {
                // Modem is IMS registered; enable VoLTE immediately unless SRV_STATUS disables it.
                mVolteEnabled = true;
            }
        } else {
            mVolteEnabled = false;
            scheduleRegRefresh();
        }
        broadcastRegistrationState(false);
    }

    private void scheduleRegRefresh() {
        if (mRegState == ImsProto.REG_REGISTERING) {
            if (mRegRefreshAttempts < 12) {
                long delayMs = (mRegRefreshAttempts < 4) ? 5000L
                        : (mRegRefreshAttempts < 8) ? 15000L : 30000L;
                mRegRefreshAttempts++;
                mHandler.removeCallbacks(mRegRefreshRunnable);
                mHandler.postDelayed(mRegRefreshRunnable, delayMs);
            }
        } else if (mRegState == ImsProto.REG_NOT_REGISTERED) {
            // Poll gently a few times after deregistration in case modem re-registers silently.
            if (mRegRefreshAttempts < 3) {
                mRegRefreshAttempts++;
                mHandler.removeCallbacks(mRegRefreshRunnable);
                mHandler.postDelayed(mRegRefreshRunnable, 15000L);
            }
        } else {
            mRegRefreshAttempts = 0;
            mHandler.removeCallbacks(mRegRefreshRunnable);
        }
    }

    private void applySrvStatusList(List<ImsProto.SrvInfo> list) {
        if (list.isEmpty()) return;
        if (!isImsOwnerSlot()) {
            mRegState = ImsProto.REG_NOT_REGISTERED;
            mVolteEnabled = false;
            broadcastRegistrationState(false);
            return;
        }
        boolean foundVoice = false;
        boolean voiceEnabled = false;
        boolean voiceRegistered = false;
        int voiceReportedReg = -1;
        for (ImsProto.SrvInfo info : list) {
            Log.d(TAG, "[slot" + mSlotId + "] SrvInfo valid=" + info.isValid
                    + " callType=" + info.callType + " status=" + info.status
                    + " accTechs=" + info.accTechStatus.size());
            if (!info.isValid) continue;
            for (ImsProto.AccessTechStatus ats : info.accTechStatus) {
                Log.d(TAG, "[slot" + mSlotId + "]   callType=" + info.callType
                        + " AccessTech mode=" + ats.networkMode
                        + " status=" + ats.status
                        + " reg=" + (ats.registered != null ? ats.registered.state : -1));
            }
            if (info.callType == ImsProto.CALL_TYPE_VOICE) {
                foundVoice = true;
                if (info.status == ImsProto.STATUS_ENABLED
                        || info.status == ImsProto.STATUS_PARTIALLY_ENABLED) {
                    voiceEnabled = true;
                }
                for (ImsProto.AccessTechStatus ats : info.accTechStatus) {
                    if (ats.status == ImsProto.STATUS_ENABLED
                            || ats.status == ImsProto.STATUS_PARTIALLY_ENABLED) {
                        voiceEnabled = true;
                    }
                    if (ats.registered != null && ats.registered.hasState) {
                        voiceReportedReg = ats.registered.state;
                        if (ats.registered.state == ImsProto.REG_REGISTERED) {
                            voiceRegistered = true;
                            mRegState = ImsProto.REG_REGISTERED;
                            if (ats.networkMode > 0) {
                                mRegRadioTech = ats.networkMode;
                            }
                        }
                    }
                }
            }
        }
        if (foundVoice) {
            mHasSrvStatus = true;
            if (!voiceRegistered && !voiceEnabled
                    && (voiceReportedReg == ImsProto.REG_NOT_REGISTERED
                        || voiceReportedReg == ImsProto.REG_REGISTERING)) {
                mRegState = voiceReportedReg;
                scheduleRegRefresh();
            } else if (voiceRegistered) {
                mRegRefreshAttempts = 0;
                mHandler.removeCallbacks(mRegRefreshRunnable);
            }
            mVolteEnabled = voiceEnabled && (mRegState == ImsProto.REG_REGISTERED);
            Log.i(TAG, "[slot" + mSlotId + "] SRV_STATUS summary: volte=" + mVolteEnabled
                    + " regState=" + mRegState + " voiceReportedReg=" + voiceReportedReg
                    + " rat=" + mRegRadioTech);
            broadcastRegistrationState(false);
        }
    }

    private void broadcastRegistrationState(boolean force) {
        if (!force && mRegState == mLastBroadcastRegState
                && mVolteEnabled == mLastBroadcastVolte
                && mRegRadioTech == mLastBroadcastRat) {
            return;
        }
        mLastBroadcastRegState = mRegState;
        mLastBroadcastVolte = mVolteEnabled;
        mLastBroadcastRat = mRegRadioTech;
        publishImsVoiceState();
        for (IImsRegistrationListener l : mRegListeners) {
            replayRegistrationToListener(l);
        }
    }

    private void publishImsVoiceState() {
        String voiceTech = "";
        if (mRegState == ImsProto.REG_REGISTERED && mVolteEnabled) {
            if (mRegRadioTech == ServiceState.RIL_RADIO_TECHNOLOGY_IWLAN) {
                voiceTech = "vowifi";
            } else {
                voiceTech = "volte";
            }
        }
        try {
            SystemProperties.set("gsm.ims.voice." + mSlotId, voiceTech);
        } catch (Throwable t) {
            Log.w(TAG, "[slot" + mSlotId + "] Failed to set gsm.ims.voice." + mSlotId, t);
        }
        try {
            Intent intent = new Intent("cc.jaxy.oos.ims.STATE_CHANGED");
            intent.putExtra("slot", mSlotId);
            intent.putExtra("voiceTech", voiceTech);
            intent.putExtra("registered", !voiceTech.isEmpty());
            intent.putExtra("rat", mRegRadioTech);
            mContext.sendBroadcast(intent);
        } catch (Throwable t) {
            Log.w(TAG, "[slot" + mSlotId + "] Failed to broadcast IMS state", t);
        }
    }

    private void replayRegistrationToListener(IImsRegistrationListener l) {
        if (l == null) return;
        int[] enabled = new int[6];
        int[] disabled = new int[6];
        Arrays.fill(enabled, ImsConfig.FeatureConstants.FEATURE_TYPE_UNKNOWN);
        Arrays.fill(disabled, ImsConfig.FeatureConstants.FEATURE_TYPE_UNKNOWN);
        for (int i = 0; i < 6; i++) {
            disabled[i] = i;
        }
        if (mRegState == ImsProto.REG_REGISTERED && mVolteEnabled) {
            int feature = (mRegRadioTech == ServiceState.RIL_RADIO_TECHNOLOGY_IWLAN)
                    ? ImsConfig.FeatureConstants.FEATURE_TYPE_VOICE_OVER_WIFI
                    : ImsConfig.FeatureConstants.FEATURE_TYPE_VOICE_OVER_LTE;
            enabled[feature] = feature;
            disabled[feature] = ImsConfig.FeatureConstants.FEATURE_TYPE_UNKNOWN;
        }
        try {
            if (mRegState == ImsProto.REG_REGISTERED) {
                l.registrationConnectedWithRadioTech(mRegRadioTech);
                l.registrationFeatureCapabilityChanged(ImsServiceClass.MMTEL, enabled, disabled);
            } else if (mRegState == ImsProto.REG_REGISTERING) {
                l.registrationProgressingWithRadioTech(mRegRadioTech);
                l.registrationFeatureCapabilityChanged(ImsServiceClass.MMTEL, enabled, disabled);
            } else {
                l.registrationFeatureCapabilityChanged(ImsServiceClass.MMTEL, enabled, disabled);
                l.registrationDisconnected(new ImsReasonInfo(
                        ImsReasonInfo.CODE_LOCAL_NOT_REGISTERED, 0, "IMS not registered"));
            }
        } catch (RemoteException e) {
            Log.w(TAG, "[slot" + mSlotId + "] Registration listener dead, removing");
            mRegListeners.remove(l);
        }
    }

    private void pollCurrentCalls() {
        if (!mSocket.isConnected()) return;
        if (mCallPollInFlight) {
            mCallPollQueued = true;
            return;
        }
        mCallPollInFlight = true;
        mSocket.sendRequest(ImsProto.MSG_ID_GET_CURRENT_CALLS, null, (err, payload) -> {
            mCallPollInFlight = false;
            if (err == ImsProto.E_SUCCESS) {
                List<ImsProto.CallInfo> calls = (payload.length > 0)
                        ? ImsProto.decodeCallList(payload, 0, payload.length)
                        : java.util.Collections.emptyList();
                reconcileCalls(calls);
            }
            if (mCallPollQueued) {
                mCallPollQueued = false;
                pollCurrentCalls();
            }
        });
    }

    private void reconcileCalls(List<ImsProto.CallInfo> calls) {
        Set<Integer> seenIndices = new HashSet<>();
        for (ImsProto.CallInfo info : calls) {
            Log.i(TAG, "[slot" + mSlotId + "] Call idx=" + info.index
                    + " state=" + info.state + " mt=" + info.isMt
                    + " fail=" + info.failCause);
            if (info.index < 0) continue;
            seenIndices.add(info.index);

            QcrilImsCallSession session;
            synchronized (mSessionsByIndex) {
                session = mSessionsByIndex.get(info.index);
            }

            if (session == null && !info.isMt && mPendingMoSession != null) {
                session = mPendingMoSession;
                mPendingMoSession = null;
                session.bindConnIndex(info.index);
                synchronized (mSessionsByIndex) {
                    mSessionsByIndex.put(info.index, session);
                }
            }

            if (session == null && info.isMt
                    && (info.state == ImsProto.CALL_STATE_INCOMING
                        || info.state == ImsProto.CALL_STATE_WAITING)) {
                handleIncomingCall(info);
                continue;
            }

            if (session != null) {
                session.updateFromCallInfo(info);
                if (session.isTerminated()) {
                    synchronized (mSessionsByIndex) {
                        mSessionsByIndex.remove(info.index);
                    }
                }
            }
        }

        // Any previously tracked session missing from the call list has ended.
        SparseArray<QcrilImsCallSession> ended = new SparseArray<>();
        synchronized (mSessionsByIndex) {
            for (int i = mSessionsByIndex.size() - 1; i >= 0; i--) {
                int idx = mSessionsByIndex.keyAt(i);
                if (!seenIndices.contains(idx)) {
                    ended.put(idx, mSessionsByIndex.valueAt(i));
                    mSessionsByIndex.removeAt(i);
                }
            }
        }
        if (ended.size() > 0) {
            // Fetch last call fail cause once for accurate disconnect reason.
            mSocket.sendRequest(ImsProto.MSG_ID_LAST_CALL_FAIL_CAUSE, null, (err, payload) -> {
                int cause = (err == ImsProto.E_SUCCESS && payload.length > 0)
                        ? ImsProto.decodeLastFailCause(payload, 0, payload.length)
                        : 0;
                for (int i = 0; i < ended.size(); i++) {
                    ended.valueAt(i).notifyTerminated(cause, null);
                }
            });
        }
    }

    private void handleIncomingCall(ImsProto.CallInfo info) {
        QcrilImsCallSession session = new QcrilImsCallSession(this, info);
        synchronized (mSessionsByIndex) {
            mSessionsByIndex.put(info.index, session);
        }
        synchronized (mPendingIncoming) {
            mPendingIncoming.put(session.getCallId(), session);
        }
        PendingIntent pi = mIncomingCallIntent;
        if (pi == null) {
            Log.e(TAG, "[slot" + mSlotId + "] Incoming VoLTE call dropped: no PendingIntent");
            return;
        }
        Intent fillIn = new Intent();
        fillIn.putExtra(ImsManager.EXTRA_CALL_ID, session.getCallId());
        fillIn.putExtra(ImsManager.EXTRA_SERVICE_ID, mServiceId);
        fillIn.putExtra(ImsManager.EXTRA_USSD, false);
        try {
            Log.i(TAG, "[slot" + mSlotId + "] Dispatching incoming VoLTE call id=" + session.getCallId());
            pi.send(mContext, ImsManager.INCOMING_CALL_RESULT_CODE, fillIn);
        } catch (PendingIntent.CanceledException e) {
            Log.e(TAG, "[slot" + mSlotId + "] Incoming call PendingIntent canceled", e);
        }
    }

    private void terminateAllActiveCalls(String reason) {
        if (mPendingMoSession != null) {
            QcrilImsCallSession s = mPendingMoSession;
            mPendingMoSession = null;
            s.notifyTerminated(0, reason);
        }
        synchronized (mSessionsByIndex) {
            for (int i = 0; i < mSessionsByIndex.size(); i++) {
                mSessionsByIndex.valueAt(i).notifyTerminated(0, reason);
            }
            mSessionsByIndex.clear();
        }
        synchronized (mPendingIncoming) {
            mPendingIncoming.clear();
        }
    }
}
