package cc.jaxy.oos.ims;

import android.app.PendingIntent;
import android.telephony.ims.ImsService;
import android.telephony.ims.feature.MMTelFeature;
import android.util.Log;
import android.util.SparseArray;

import com.android.ims.ImsCallProfile;
import com.android.ims.internal.IImsCallSession;
import com.android.ims.internal.IImsCallSessionListener;
import com.android.ims.internal.IImsConfig;
import com.android.ims.internal.IImsRegistrationListener;

/**
 * Android 8.1 ImsService bridging Qualcomm QCRIL (/dev/socket/qmux_radio/rild_ims{0,1})
 * to Android's Telephony/ImsPhone stack for VoLTE voice calls on Nokia 8110 4G (argon).
 */
public final class QcrilImsService extends ImsService {
    private static final String TAG = "QcrilImsService";

    private final SparseArray<SlotImsController> mControllers = new SparseArray<>();

    private synchronized SlotImsController getOrCreateController(int slotId) {
        SlotImsController c = mControllers.get(slotId);
        if (c == null) {
            Log.i(TAG, "Creating SlotImsController for slot " + slotId);
            c = new SlotImsController(getApplicationContext(), slotId);
            mControllers.put(slotId, c);
        }
        return c;
    }

    @Override
    public MMTelFeature onCreateMMTelImsFeature(int slotId) {
        Log.i(TAG, "onCreateMMTelImsFeature slot=" + slotId);
        return new QcrilMMTelFeature(getOrCreateController(slotId));
    }

    @Override
    public MMTelFeature onCreateEmergencyMMTelImsFeature(int slotId) {
        Log.i(TAG, "onCreateEmergencyMMTelImsFeature slot=" + slotId);
        return new QcrilMMTelFeature(getOrCreateController(slotId));
    }

    @Override
    public void onDestroy() {
        synchronized (this) {
            for (int i = 0; i < mControllers.size(); i++) {
                mControllers.valueAt(i).shutdown();
            }
            mControllers.clear();
        }
        super.onDestroy();
    }

    private static final class QcrilMMTelFeature extends MMTelFeature {
        private final SlotImsController mController;
        private final SlotImsController.FeatureStateObserver mStateObserver = this::setFeatureState;

        QcrilMMTelFeature(SlotImsController controller) {
            mController = controller;
            setFeatureState(controller.getFeatureState());
            mController.addStateObserver(mStateObserver);
        }

        @Override
        public int startSession(PendingIntent incomingCallIntent, IImsRegistrationListener listener) {
            return mController.startSession(incomingCallIntent, listener);
        }

        @Override
        public void endSession(int sessionId) {
            mController.endSession(sessionId);
        }

        @Override
        public boolean isConnected(int callSessionType, int callType) {
            return mController.isConnected(callSessionType, callType);
        }

        @Override
        public boolean isOpened() {
            return mController.isOpened();
        }

        @Override
        public void addRegistrationListener(IImsRegistrationListener listener) {
            mController.addRegistrationListener(listener);
        }

        @Override
        public void removeRegistrationListener(IImsRegistrationListener listener) {
            mController.removeRegistrationListener(listener);
        }

        @Override
        public ImsCallProfile createCallProfile(int sessionId, int callSessionType, int callType) {
            return mController.createCallProfile(sessionId, callSessionType, callType);
        }

        @Override
        public IImsCallSession createCallSession(int sessionId, ImsCallProfile profile,
                IImsCallSessionListener listener) {
            return mController.createCallSession(sessionId, profile, listener);
        }

        @Override
        public IImsCallSession getPendingCallSession(int sessionId, String callId) {
            return mController.getPendingCallSession(sessionId, callId);
        }

        @Override
        public IImsConfig getConfigInterface() {
            return mController.getConfigInterface();
        }

        @Override
        public void turnOnIms() {
            mController.turnOnIms();
        }

        @Override
        public void turnOffIms() {
            mController.turnOffIms();
        }

        @Override
        public void onFeatureRemoved() {
            mController.removeStateObserver(mStateObserver);
        }
    }
}
