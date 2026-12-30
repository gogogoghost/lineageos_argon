package cc.jaxy.oos.ims;

import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.os.Handler;
import android.util.Log;
import android.util.SparseArray;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Persistent framed Unix-domain client for Qualcomm QCRIL's /dev/socket/qmux_radio/rild_ims{slot}.
 *
 * Frame layout (verified from libril-qc-qmi-1.so):
 *   [4 bytes big-endian totalLen = 1 + tagLen + payloadLen]
 *   [1 byte tagLen]
 *   [tagLen bytes nanopb ims_MsgTag]
 *   [payloadLen bytes nanopb message payload]
 */
final class QcrilImsSocket {
    private static final String TAG = "QcrilImsSocket";
    private static final int MAX_FRAME_LEN = 65536;

    interface Listener {
        void onSocketConnected();
        void onSocketDisconnected();
        void onUnsolicited(int msgId, byte[] payload);
    }

    interface ResponseCallback {
        void onResponse(int error, byte[] payload);
    }

    private final int mSlotId;
    private final String mSocketPath;
    private final Handler mCallbackHandler;
    private final Listener mListener;
    private final AtomicInteger mTokenSeq = new AtomicInteger(1);
    private final Object mWriteLock = new Object();
    private final SparseArray<ResponseCallback> mPending = new SparseArray<>();

    private volatile boolean mStopped;
    private volatile LocalSocket mSocket;
    private volatile OutputStream mOut;
    private Thread mReaderThread;

    QcrilImsSocket(int slotId, Handler callbackHandler, Listener listener) {
        mSlotId = slotId;
        mSocketPath = "/dev/socket/qmux_radio/rild_ims" + slotId;
        mCallbackHandler = callbackHandler;
        mListener = listener;
    }

    void start() {
        mStopped = false;
        mReaderThread = new Thread(this::runLoop, "QcrilImsRx-" + mSlotId);
        mReaderThread.start();
    }

    void stop() {
        mStopped = true;
        closeSocketQuietly();
        if (mReaderThread != null) {
            mReaderThread.interrupt();
        }
    }

    boolean isConnected() {
        return mSocket != null && mOut != null;
    }

    void sendRequest(int msgId, byte[] payload, ResponseCallback cb) {
        int token = mTokenSeq.getAndIncrement();
        if (token <= 0) {
            mTokenSeq.set(1);
            token = 1;
        }
        if (cb != null) {
            synchronized (mPending) {
                mPending.put(token, cb);
            }
        }
        byte[] tagBytes = ImsProto.encodeMsgTag(token, ImsProto.TYPE_REQUEST, msgId, 0);
        byte[] body = (payload != null) ? payload : new byte[0];
        int totalLen = 1 + tagBytes.length + body.length;
        byte[] frame = new byte[4 + totalLen];
        frame[0] = (byte) ((totalLen >>> 24) & 0xff);
        frame[1] = (byte) ((totalLen >>> 16) & 0xff);
        frame[2] = (byte) ((totalLen >>> 8) & 0xff);
        frame[3] = (byte) (totalLen & 0xff);
        frame[4] = (byte) (tagBytes.length & 0xff);
        System.arraycopy(tagBytes, 0, frame, 5, tagBytes.length);
        if (body.length > 0) {
            System.arraycopy(body, 0, frame, 5 + tagBytes.length, body.length);
        }

        synchronized (mWriteLock) {
            OutputStream out = mOut;
            if (out == null) {
                Log.w(TAG, "[slot" + mSlotId + "] sendRequest(" + msgId + ") dropped: socket disconnected");
                failPendingToken(token);
                return;
            }
            try {
                out.write(frame);
                out.flush();
            } catch (IOException e) {
                Log.w(TAG, "[slot" + mSlotId + "] sendRequest(" + msgId + ") write failed: " + e.getMessage());
                failPendingToken(token);
                closeSocketQuietly();
            }
        }
    }

    private void failPendingToken(int token) {
        ResponseCallback cb;
        synchronized (mPending) {
            cb = mPending.get(token);
            if (cb != null) {
                mPending.remove(token);
            }
        }
        if (cb != null) {
            mCallbackHandler.post(() -> cb.onResponse(-1, new byte[0]));
        }
    }

    private void failAllPending() {
        SparseArray<ResponseCallback> copy;
        synchronized (mPending) {
            if (mPending.size() == 0) return;
            copy = mPending.clone();
            mPending.clear();
        }
        mCallbackHandler.post(() -> {
            for (int i = 0; i < copy.size(); i++) {
                ResponseCallback cb = copy.valueAt(i);
                if (cb != null) cb.onResponse(-1, new byte[0]);
            }
        });
    }

    private void runLoop() {
        int backoffMs = 1000;
        while (!mStopped) {
            LocalSocket sock = null;
            try {
                sock = new LocalSocket();
                sock.connect(new LocalSocketAddress(mSocketPath, LocalSocketAddress.Namespace.FILESYSTEM));
                synchronized (mWriteLock) {
                    mSocket = sock;
                    mOut = sock.getOutputStream();
                }
                backoffMs = 1000;
                Log.i(TAG, "[slot" + mSlotId + "] Connected to " + mSocketPath);
                mCallbackHandler.post(mListener::onSocketConnected);

                InputStream in = sock.getInputStream();
                byte[] lenBuf = new byte[4];
                while (!mStopped) {
                    if (!readFully(in, lenBuf, 4)) {
                        break;
                    }
                    int totalLen = ((lenBuf[0] & 0xff) << 24)
                            | ((lenBuf[1] & 0xff) << 16)
                            | ((lenBuf[2] & 0xff) << 8)
                            | (lenBuf[3] & 0xff);
                    if (totalLen <= 0 || totalLen > MAX_FRAME_LEN) {
                        Log.e(TAG, "[slot" + mSlotId + "] Invalid frame length: " + totalLen);
                        break;
                    }
                    byte[] frame = new byte[totalLen];
                    if (!readFully(in, frame, totalLen)) {
                        break;
                    }
                    dispatchFrame(frame);
                }
            } catch (IOException e) {
                if (!mStopped) {
                    Log.w(TAG, "[slot" + mSlotId + "] Socket error on " + mSocketPath + ": " + e.getMessage());
                }
            } finally {
                boolean wasConnected = (mSocket != null);
                closeSocketQuietly();
                failAllPending();
                if (wasConnected) {
                    mCallbackHandler.post(mListener::onSocketDisconnected);
                }
            }
            if (!mStopped) {
                try {
                    Thread.sleep(backoffMs);
                } catch (InterruptedException ignored) {
                }
                backoffMs = Math.min(backoffMs * 2, 5000);
            }
        }
    }

    private void dispatchFrame(byte[] frame) {
        int tagLen = frame[0] & 0xff;
        if (1 + tagLen > frame.length) {
            Log.w(TAG, "[slot" + mSlotId + "] Truncated frame tagLen=" + tagLen + " total=" + frame.length);
            return;
        }
        ImsProto.MsgTag tag = ImsProto.decodeMsgTag(frame, 1, tagLen);
        int payloadOff = 1 + tagLen;
        int payloadLen = frame.length - payloadOff;
        byte[] payload = new byte[payloadLen];
        if (payloadLen > 0) {
            System.arraycopy(frame, payloadOff, payload, 0, payloadLen);
        }

        if (tag.type == ImsProto.TYPE_RESPONSE) {
            ResponseCallback cb;
            synchronized (mPending) {
                cb = mPending.get(tag.token);
                if (cb != null) {
                    mPending.remove(tag.token);
                }
            }
            if (cb != null) {
                final int err = tag.error;
                mCallbackHandler.post(() -> cb.onResponse(err, payload));
            } else {
                Log.d(TAG, "[slot" + mSlotId + "] Unmatched RESP id=" + tag.id
                        + " token=" + tag.token + " err=" + tag.error);
            }
        } else if (tag.type == ImsProto.TYPE_UNSOL_RESPONSE) {
            final int id = tag.id;
            mCallbackHandler.post(() -> mListener.onUnsolicited(id, payload));
        } else {
            Log.d(TAG, "[slot" + mSlotId + "] Ignored frame type=" + tag.type + " id=" + tag.id);
        }
    }

    private static boolean readFully(InputStream in, byte[] buf, int len) throws IOException {
        int off = 0;
        while (off < len) {
            int n = in.read(buf, off, len - off);
            if (n < 0) return false;
            off += n;
        }
        return true;
    }

    private void closeSocketQuietly() {
        synchronized (mWriteLock) {
            LocalSocket s = mSocket;
            mSocket = null;
            mOut = null;
            if (s != null) {
                try {
                    s.close();
                } catch (IOException ignored) {
                }
            }
        }
    }
}
