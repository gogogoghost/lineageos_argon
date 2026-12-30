package cc.jaxy.oos.ims;

import android.os.Message;
import android.os.RemoteException;
import android.telephony.ServiceState;
import android.telephony.ims.stub.ImsCallSessionImplBase;
import android.text.TextUtils;
import android.util.Log;

import com.android.ims.ImsCallProfile;
import com.android.ims.ImsReasonInfo;
import com.android.ims.ImsStreamMediaProfile;
import com.android.ims.internal.IImsCallSessionListener;
import com.android.ims.internal.ImsCallSession;

/**
 * Per-call VoLTE session bridging Android's ImsCall / ImsPhoneCallTracker to QCRIL IMS requests.
 */
final class QcrilImsCallSession extends ImsCallSessionImplBase {
    private static final String TAG = "QcrilImsCallSession";

    private final SlotImsController mController;
    private final boolean mIsMt;
    private String mCallId;
    private int mConnIndex = -1;
    private int mState = ImsCallSession.State.IDLE;
    private boolean mProgressingSent;
    private boolean mEstablished;
    private boolean mHeld;
    private boolean mMultiparty;
    private boolean mUserTerminated;
    private boolean mTerminatedNotified;

    private ImsCallProfile mCallProfile;
    private ImsCallProfile mLocalProfile;
    private ImsCallProfile mRemoteProfile;
    private IImsCallSessionListener mListener;

    /** MO constructor */
    QcrilImsCallSession(SlotImsController controller, String tempCallId,
            ImsCallProfile profile, IImsCallSessionListener listener) {
        mController = controller;
        mIsMt = false;
        mCallId = tempCallId;
        mCallProfile = ensureProfile(profile);
        mLocalProfile = createAudioProfile();
        mRemoteProfile = createAudioProfile();
        mListener = listener;
        mState = ImsCallSession.State.IDLE;
    }

    /** MT constructor */
    QcrilImsCallSession(SlotImsController controller, ImsProto.CallInfo info) {
        mController = controller;
        mIsMt = true;
        mConnIndex = info.index;
        mCallId = String.valueOf(info.index);
        mCallProfile = createAudioProfile();
        updateProfileFromCallInfo(info);
        mLocalProfile = createAudioProfile();
        mRemoteProfile = createAudioProfile();
        mState = ImsCallSession.State.INITIATED;
    }

    private ImsCallProfile createAudioProfile() {
        ImsCallProfile p = new ImsCallProfile(
                ImsCallProfile.SERVICE_TYPE_NORMAL, ImsCallProfile.CALL_TYPE_VOICE);
        p.mMediaProfile = new ImsStreamMediaProfile(
                ImsStreamMediaProfile.AUDIO_QUALITY_AMR_WB,
                ImsStreamMediaProfile.DIRECTION_SEND_RECEIVE,
                ImsStreamMediaProfile.VIDEO_QUALITY_NONE,
                ImsStreamMediaProfile.DIRECTION_INVALID);
        p.setCallExtra(ImsCallProfile.EXTRA_CALL_RAT_TYPE,
                String.valueOf(mController.getRegRadioTech()));
        return p;
    }

    private ImsCallProfile ensureProfile(ImsCallProfile src) {
        ImsCallProfile p = (src != null) ? src : createAudioProfile();
        if (p.mMediaProfile == null) {
            p.mMediaProfile = createAudioProfile().mMediaProfile;
        }
        p.setCallExtra(ImsCallProfile.EXTRA_CALL_RAT_TYPE,
                String.valueOf(mController.getRegRadioTech()));
        return p;
    }

    int getConnIndex() {
        return mConnIndex;
    }

    void bindConnIndex(int connIndex) {
        mConnIndex = connIndex;
        mCallId = String.valueOf(connIndex);
    }

    boolean isMt() {
        return mIsMt;
    }

    boolean isTerminated() {
        return mState == ImsCallSession.State.TERMINATED;
    }

    @Override
    public void close() {
        mState = ImsCallSession.State.TERMINATED;
        mListener = null;
        mController.onSessionClosed(this);
    }

    @Override
    public String getCallId() {
        return mCallId;
    }

    @Override
    public ImsCallProfile getCallProfile() {
        return mCallProfile;
    }

    @Override
    public ImsCallProfile getLocalCallProfile() {
        return mLocalProfile;
    }

    @Override
    public ImsCallProfile getRemoteCallProfile() {
        return mRemoteProfile;
    }

    @Override
    public String getProperty(String name) {
        return mCallProfile != null ? mCallProfile.getCallExtra(name) : null;
    }

    @Override
    public int getState() {
        return mState;
    }

    @Override
    public boolean isInCall() {
        return mState == ImsCallSession.State.INITIATED
                || mState == ImsCallSession.State.NEGOTIATING
                || mState == ImsCallSession.State.ESTABLISHING
                || mState == ImsCallSession.State.ESTABLISHED
                || mState == ImsCallSession.State.RENEGOTIATING
                || mState == ImsCallSession.State.REESTABLISHING;
    }

    @Override
    public boolean isMultiparty() {
        return mMultiparty;
    }

    @Override
    public void setListener(IImsCallSessionListener listener) {
        mListener = listener;
    }

    @Override
    public void setMute(boolean muted) {
        Log.d(TAG, "setMute(" + muted + ") callId=" + mCallId);
    }

    @Override
    public void start(String callee, ImsCallProfile profile) {
        if (profile != null) {
            mCallProfile = ensureProfile(profile);
        }
        if (!TextUtils.isEmpty(callee)) {
            mCallProfile.setCallExtra(ImsCallProfile.EXTRA_OI, callee);
        }
        mState = ImsCallSession.State.INITIATED;
        int oir = mCallProfile.getCallExtraInt(ImsCallProfile.EXTRA_OIR, ImsCallProfile.OIR_DEFAULT);
        int clir = mapOirToClir(oir);
        int presentation = mapOirToPresentation(oir);
        Log.i(TAG, "MO VoLTE start: callId=" + mCallId + " clir=" + clir);
        mController.dial(this, callee, clir, presentation);
    }

    @Override
    public void accept(int callType, ImsStreamMediaProfile profile) {
        Log.i(TAG, "MT VoLTE accept: callId=" + mCallId + " connIndex=" + mConnIndex);
        mState = ImsCallSession.State.ESTABLISHING;
        mController.answer(this);
    }

    @Override
    public void reject(int reason) {
        Log.i(TAG, "MT VoLTE reject: callId=" + mCallId + " reason=" + reason);
        mUserTerminated = true;
        if (mTerminatedNotified) {
            forceNotifyTerminated(0, "Already terminated");
            return;
        }
        mState = ImsCallSession.State.TERMINATING;
        mController.hangup(this, reason);
    }

    @Override
    public void terminate(int reason) {
        Log.i(TAG, "VoLTE terminate: callId=" + mCallId + " connIndex=" + mConnIndex + " reason=" + reason);
        mUserTerminated = true;
        if (mTerminatedNotified) {
            forceNotifyTerminated(0, "Already terminated");
            return;
        }
        mState = ImsCallSession.State.TERMINATING;
        mController.hangup(this, reason);
    }

    @Override
    public void hold(ImsStreamMediaProfile profile) {
        Log.i(TAG, "VoLTE hold: callId=" + mCallId + " connIndex=" + mConnIndex);
        mController.hold(this);
    }

    @Override
    public void resume(ImsStreamMediaProfile profile) {
        Log.i(TAG, "VoLTE resume: callId=" + mCallId + " connIndex=" + mConnIndex);
        mController.resume(this);
    }

    @Override
    public void sendDtmf(char c, Message result) {
        mController.sendDtmf(c, result);
    }

    @Override
    public void startDtmf(char c) {
        mController.startDtmf(c);
    }

    @Override
    public void stopDtmf() {
        mController.stopDtmf();
    }

    // ---- Callbacks from SlotImsController (always invoked on controller Handler thread) ----

    void onDialFailed(int qcrilError) {
        if (mTerminatedNotified) return;
        mTerminatedNotified = true;
        mState = ImsCallSession.State.TERMINATED;
        IImsCallSessionListener l = mListener;
        if (l != null) {
            try {
                // Allow ImsPhoneCallTracker to fall back to CS/CSFB if VoLTE dial is rejected.
                l.callSessionStartFailed(this, new ImsReasonInfo(
                        ImsReasonInfo.CODE_LOCAL_CALL_CS_RETRY_REQUIRED, qcrilError,
                        "QCRIL DIAL failed, retry CS"));
            } catch (RemoteException e) {
                Log.w(TAG, "callSessionStartFailed remote err", e);
            }
        }
    }

    void onHoldFailed(int qcrilError) {
        IImsCallSessionListener l = mListener;
        if (l != null) {
            try {
                l.callSessionHoldFailed(this, new ImsReasonInfo(
                        ImsReasonInfo.CODE_SUPP_SVC_FAILED, qcrilError, "HOLD failed"));
            } catch (RemoteException e) {
                Log.w(TAG, "callSessionHoldFailed remote err", e);
            }
        }
    }

    void onResumeFailed(int qcrilError) {
        IImsCallSessionListener l = mListener;
        if (l != null) {
            try {
                l.callSessionResumeFailed(this, new ImsReasonInfo(
                        ImsReasonInfo.CODE_SUPP_SVC_FAILED, qcrilError, "RESUME failed"));
            } catch (RemoteException e) {
                Log.w(TAG, "callSessionResumeFailed remote err", e);
            }
        }
    }

    void onRingbackTone(boolean playLocalTone) {
        if (mEstablished || mTerminatedNotified
                || mState == ImsCallSession.State.TERMINATING
                || mState == ImsCallSession.State.TERMINATED) {
            return;
        }
        if (mCallProfile != null && mCallProfile.mMediaProfile != null) {
            mCallProfile.mMediaProfile.mAudioDirection = playLocalTone
                    ? ImsStreamMediaProfile.DIRECTION_INACTIVE
                    : ImsStreamMediaProfile.DIRECTION_SEND_RECEIVE;
            IImsCallSessionListener l = mListener;
            if (l != null) {
                try {
                    mProgressingSent = true;
                    l.callSessionProgressing(this, mCallProfile.mMediaProfile);
                } catch (RemoteException e) {
                    Log.w(TAG, "callSessionProgressing(rbt) remote err", e);
                }
            }
        }
    }

    void updateFromCallInfo(ImsProto.CallInfo info) {
        if (mTerminatedNotified) return;
        if (mConnIndex < 0 && info.index >= 0) {
            bindConnIndex(info.index);
        }
        mMultiparty = info.isMpty;
        updateProfileFromCallInfo(info);

        IImsCallSessionListener l = mListener;
        switch (info.state) {
            case ImsProto.CALL_STATE_DIALING:
                mState = ImsCallSession.State.INITIATED;
                break;

            case ImsProto.CALL_STATE_ALERTING:
                mState = ImsCallSession.State.NEGOTIATING;
                if (!mProgressingSent && l != null) {
                    mProgressingSent = true;
                    try {
                        l.callSessionProgressing(this, mCallProfile.mMediaProfile);
                    } catch (RemoteException e) {
                        Log.w(TAG, "callSessionProgressing remote err", e);
                    }
                }
                break;

            case ImsProto.CALL_STATE_ACTIVE:
                mState = ImsCallSession.State.ESTABLISHED;
                if (!mEstablished) {
                    mEstablished = true;
                    mHeld = false;
                    if (mCallProfile.mMediaProfile != null) {
                        mCallProfile.mMediaProfile.mAudioDirection =
                                ImsStreamMediaProfile.DIRECTION_SEND_RECEIVE;
                    }
                    if (l != null) {
                        try {
                            l.callSessionStarted(this, mCallProfile);
                        } catch (RemoteException e) {
                            Log.w(TAG, "callSessionStarted remote err", e);
                        }
                    }
                } else if (mHeld) {
                    mHeld = false;
                    if (l != null) {
                        try {
                            l.callSessionResumed(this, mCallProfile);
                        } catch (RemoteException e) {
                            Log.w(TAG, "callSessionResumed remote err", e);
                        }
                    }
                }
                break;

            case ImsProto.CALL_STATE_HOLDING:
                mState = ImsCallSession.State.ESTABLISHED;
                if (!mHeld) {
                    mHeld = true;
                    if (l != null) {
                        try {
                            l.callSessionHeld(this, mCallProfile);
                        } catch (RemoteException e) {
                            Log.w(TAG, "callSessionHeld remote err", e);
                        }
                    }
                }
                break;

            case ImsProto.CALL_STATE_END:
                notifyTerminated(info.failCause, info.networkErrorString);
                break;

            default:
                break;
        }
    }

    void notifyTerminated(int failCause, String extraMsg) {
        if (mTerminatedNotified) return;
        mTerminatedNotified = true;
        mState = ImsCallSession.State.TERMINATED;
        ImsReasonInfo reason = mapDisconnectReason(failCause, extraMsg);
        Log.i(TAG, "VoLTE call terminated: callId=" + mCallId + " progressing=" + mProgressingSent
                + " established=" + mEstablished + " reason=" + reason);
        IImsCallSessionListener l = mListener;
        if (l != null) {
            try {
                // ImsPhoneCallTracker.onCallStartFailed() only handles mPendingMO != null.
                // Once callSessionProgressing() was sent, mPendingMO is cleared and
                // callSessionTerminated() MUST be invoked so the call does not wedge.
                if (!mProgressingSent && !mEstablished && !mIsMt && !mUserTerminated && failCause > 0) {
                    l.callSessionStartFailed(this, reason);
                } else {
                    l.callSessionTerminated(this, reason);
                }
            } catch (RemoteException e) {
                Log.w(TAG, "callSessionTerminated remote err", e);
            }
        }
    }

    void forceNotifyTerminated(int failCause, String extraMsg) {
        mTerminatedNotified = true;
        mState = ImsCallSession.State.TERMINATED;
        ImsReasonInfo reason = mapDisconnectReason(failCause, extraMsg);
        Log.i(TAG, "VoLTE call force-terminated: callId=" + mCallId + " reason=" + reason);
        IImsCallSessionListener l = mListener;
        if (l != null) {
            try {
                l.callSessionTerminated(this, reason);
            } catch (RemoteException e) {
                Log.w(TAG, "forceNotifyTerminated remote err", e);
            }
        }
    }

    private void updateProfileFromCallInfo(ImsProto.CallInfo info) {
        if (!TextUtils.isEmpty(info.number)) {
            mCallProfile.setCallExtra(ImsCallProfile.EXTRA_OI, info.number);
        }
        if (!TextUtils.isEmpty(info.name)) {
            mCallProfile.setCallExtra(ImsCallProfile.EXTRA_CNA, info.name);
        }
        mCallProfile.setCallExtraInt(ImsCallProfile.EXTRA_OIR,
                mapPresentationToOir(info.numberPresentation));
        mCallProfile.setCallExtra(ImsCallProfile.EXTRA_CALL_RAT_TYPE,
                String.valueOf(mController.getRegRadioTech()));
    }

    private ImsReasonInfo mapDisconnectReason(int failCause, String extraMsg) {
        if (mUserTerminated) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_USER_TERMINATED, failCause, extraMsg);
        }
        if (failCause == 380 /* SIP_ALTERNATIVE_SERVICE */ || failCause == 146 /* CS_RETRY_REQUIRED */) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_LOCAL_CALL_CS_RETRY_REQUIRED, failCause, extraMsg);
        }
        if (failCause == 0 || failCause == 16 /* NORMAL_CLEARING */ || failCause == 501) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_USER_TERMINATED_BY_REMOTE, failCause, extraMsg);
        }
        if (failCause == 17 /* USER_BUSY */ || failCause == 486 || failCause == 600) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_BUSY, failCause, extraMsg);
        }
        if (failCause == 404 || failCause == 1 /* UNOBTAINABLE_NUMBER */) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_NOT_FOUND, failCause, extraMsg);
        }
        if (failCause == 480) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_TEMPRARILY_UNAVAILABLE, failCause, extraMsg);
        }
        if (failCause == 487) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_REQUEST_CANCELLED, failCause, extraMsg);
        }
        if (failCause == 603) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_USER_REJECTED, failCause, extraMsg);
        }
        if (failCause == 503) {
            return new ImsReasonInfo(ImsReasonInfo.CODE_SIP_SERVICE_UNAVAILABLE, failCause, extraMsg);
        }
        return new ImsReasonInfo(ImsReasonInfo.CODE_USER_TERMINATED_BY_REMOTE, failCause, extraMsg);
    }

    private static int mapOirToClir(int oir) {
        switch (oir) {
            case ImsCallProfile.OIR_PRESENTATION_RESTRICTED:
                return 1; // CLIR_INVOCATION
            case ImsCallProfile.OIR_PRESENTATION_NOT_RESTRICTED:
                return 2; // CLIR_SUPPRESSION
            default:
                return 0; // CLIR_DEFAULT
        }
    }

    private static int mapOirToPresentation(int oir) {
        switch (oir) {
            case ImsCallProfile.OIR_PRESENTATION_RESTRICTED:
                return ImsProto.IP_PRESENTATION_RESTRICTED;
            case ImsCallProfile.OIR_PRESENTATION_NOT_RESTRICTED:
                return ImsProto.IP_PRESENTATION_ALLOWED;
            default:
                return ImsProto.IP_PRESENTATION_DEFAULT;
        }
    }

    private static int mapPresentationToOir(int presentation) {
        switch (presentation) {
            case 0: // ALLOWED
                return ImsCallProfile.OIR_PRESENTATION_NOT_RESTRICTED;
            case 1: // RESTRICTED
                return ImsCallProfile.OIR_PRESENTATION_RESTRICTED;
            case 2: // UNKNOWN
                return ImsCallProfile.OIR_PRESENTATION_UNKNOWN;
            case 3: // PAYPHONE
                return ImsCallProfile.OIR_PRESENTATION_PAYPHONE;
            default:
                return ImsCallProfile.OIR_PRESENTATION_NOT_RESTRICTED;
        }
    }
}
