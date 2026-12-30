package cc.jaxy.oos.ims;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Minimal zero-dependency protobuf encoder/decoder matching the exact nanopb
 * wire schema compiled into stock Qualcomm libril-qc-qmi-1.so on Nokia 8110 4G.
 */
final class ImsProto {
    // ims_MsgType
    static final int TYPE_REQUEST = 1;
    static final int TYPE_RESPONSE = 2;
    static final int TYPE_UNSOL_RESPONSE = 3;
    static final int TYPE_UNKNOWN = 4;

    // ims_MsgId (verified from qcril_qmi_ims_msg_table @ 0x7215a0)
    static final int MSG_ID_IMS_REGISTRATION_STATE = 1;
    static final int MSG_ID_DIAL = 2;
    static final int MSG_ID_ANSWER = 3;
    static final int MSG_ID_HANGUP = 4;
    static final int MSG_ID_LAST_CALL_FAIL_CAUSE = 5;
    static final int MSG_ID_GET_CURRENT_CALLS = 6;
    static final int MSG_ID_HANGUP_WAITING_OR_BACKGROUND = 7;
    static final int MSG_ID_HANGUP_FOREGROUND_RESUME_BACKGROUND = 8;
    static final int MSG_ID_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE = 9;
    static final int MSG_ID_DTMF = 13;
    static final int MSG_ID_DTMF_START = 14;
    static final int MSG_ID_DTMF_STOP = 15;
    static final int MSG_ID_REG_STATE_CHANGE = 26;
    static final int MSG_ID_QUERY_SERVICE_STATUS = 29;
    static final int MSG_ID_SET_SERVICE_STATUS = 30;
    static final int MSG_ID_HOLD = 37;
    static final int MSG_ID_RESUME = 38;

    static final int MSG_ID_UNSOL_CALL_STATE_CHANGED = 201;
    static final int MSG_ID_UNSOL_CALL_RING = 202;
    static final int MSG_ID_UNSOL_RINGBACK_TONE = 203;
    static final int MSG_ID_UNSOL_NETWORK_STATE_CHANGED = 204;
    static final int MSG_ID_UNSOL_ENTER_ECBM = 205;
    static final int MSG_ID_UNSOL_EXIT_ECBM = 206;
    static final int MSG_ID_UNSOL_HANDOVER = 208;
    static final int MSG_ID_UNSOL_SRV_STATUS_UPDATE = 210;
    static final int MSG_ID_UNSOL_SUPP_SVC_NOTIFICATION = 211;
    static final int MSG_ID_UNSOL_RADIO_STATE_CHANGED = 213;

    // ims_Error
    static final int E_SUCCESS = 0;

    // ims_Registration_RegState (verified from qcril_qmi_ims_map_qmi_ims_reg_state_to_ims_reg_state)
    static final int REG_REGISTERED = 1;
    static final int REG_NOT_REGISTERED = 2;
    static final int REG_REGISTERING = 3;

    // ims_CallType
    static final int CALL_TYPE_VOICE = 0;
    static final int CALL_TYPE_VT_TX = 1;
    static final int CALL_TYPE_VT_RX = 2;
    static final int CALL_TYPE_VT = 3;
    static final int CALL_TYPE_VT_NODIR = 4;

    // ims_CallDomain
    static final int CALL_DOMAIN_UNKNOWN = 0;
    static final int CALL_DOMAIN_CS = 1;
    static final int CALL_DOMAIN_PS = 2;
    static final int CALL_DOMAIN_AUTOMATIC = 3;

    // ims_CallState
    static final int CALL_STATE_ACTIVE = 0;
    static final int CALL_STATE_HOLDING = 1;
    static final int CALL_STATE_DIALING = 2;
    static final int CALL_STATE_ALERTING = 3;
    static final int CALL_STATE_INCOMING = 4;
    static final int CALL_STATE_WAITING = 5;
    static final int CALL_STATE_END = 6;

    // ims_StatusType
    static final int STATUS_DISABLED = 0;
    static final int STATUS_PARTIALLY_ENABLED = 1;
    static final int STATUS_ENABLED = 2;

    // ims_IpPresentation
    static final int IP_PRESENTATION_ALLOWED = 0;
    static final int IP_PRESENTATION_RESTRICTED = 1;
    static final int IP_PRESENTATION_DEFAULT = 2;

    // ims_RadioTechType
    static final int RADIO_TECH_LTE = 14;
    static final int RADIO_TECH_IWLAN = 18;

    // Protobuf wire types
    private static final int WIRE_VARINT = 0;
    private static final int WIRE_FIXED64 = 1;
    private static final int WIRE_DELIMITED = 2;
    private static final int WIRE_FIXED32 = 5;

    static final class MsgTag {
        int token;
        int type;
        int id;
        int error;
    }

    static final class Registration {
        int state = REG_NOT_REGISTERED;
        int errorCode;
        String errorMessage;
        int radioTech = RADIO_TECH_LTE;
        boolean hasState;
        boolean hasRadioTech;
    }

    static final class AccessTechStatus {
        int networkMode;
        int status;
        int restrictionCause;
        Registration registered;
    }

    static final class SrvInfo {
        boolean isValid;
        int type;
        int callType = -1;
        int status = -1;
        final List<AccessTechStatus> accTechStatus = new ArrayList<>();
    }

    static final class CallInfo {
        int state = CALL_STATE_END;
        int index = -1;
        int toa;
        boolean isMpty;
        boolean isMt;
        boolean isVoice = true;
        String number;
        int numberPresentation;
        String name;
        int namePresentation;
        int callType = CALL_TYPE_VOICE;
        int callDomain = CALL_DOMAIN_PS;
        int failCause;
        String networkErrorString;
    }

    private ImsProto() {}

    // ---- Low-level protobuf writer ----

    static final class Writer {
        private final ByteArrayOutputStream out = new ByteArrayOutputStream(64);

        void writeVarintField(int fieldNum, long value) {
            writeTag(fieldNum, WIRE_VARINT);
            writeRawVarint(value);
        }

        void writeFixed32Field(int fieldNum, int value) {
            writeTag(fieldNum, WIRE_FIXED32);
            out.write(value & 0xff);
            out.write((value >>> 8) & 0xff);
            out.write((value >>> 16) & 0xff);
            out.write((value >>> 24) & 0xff);
        }

        void writeStringField(int fieldNum, String value) {
            if (value == null) return;
            writeBytesField(fieldNum, value.getBytes(StandardCharsets.UTF_8));
        }

        void writeBytesField(int fieldNum, byte[] value) {
            if (value == null) return;
            writeTag(fieldNum, WIRE_DELIMITED);
            writeRawVarint(value.length);
            out.write(value, 0, value.length);
        }

        private void writeTag(int fieldNum, int wireType) {
            writeRawVarint(((long) fieldNum << 3) | (wireType & 0x7));
        }

        private void writeRawVarint(long v) {
            long u = v;
            while ((u & ~0x7fL) != 0) {
                out.write((int) ((u & 0x7fL) | 0x80L));
                u >>>= 7;
            }
            out.write((int) (u & 0x7fL));
        }

        byte[] toByteArray() {
            return out.toByteArray();
        }
    }

    // ---- Low-level protobuf reader ----

    static final class Reader {
        private final byte[] buf;
        private int pos;
        private final int end;

        Reader(byte[] buf, int off, int len) {
            this.buf = buf;
            this.pos = off;
            this.end = Math.min(buf.length, off + len);
        }

        boolean hasMore() {
            return pos < end;
        }

        int readTag() {
            return (int) readVarint();
        }

        long readVarint() {
            long result = 0;
            int shift = 0;
            while (pos < end && shift < 64) {
                int b = buf[pos++] & 0xff;
                result |= (long) (b & 0x7f) << shift;
                if ((b & 0x80) == 0) return result;
                shift += 7;
            }
            return result;
        }

        int readFixed32() {
            if (pos + 4 > end) {
                pos = end;
                return 0;
            }
            int v = (buf[pos] & 0xff)
                    | ((buf[pos + 1] & 0xff) << 8)
                    | ((buf[pos + 2] & 0xff) << 16)
                    | ((buf[pos + 3] & 0xff) << 24);
            pos += 4;
            return v;
        }

        byte[] readBytes() {
            int len = (int) readVarint();
            if (len < 0 || pos + len > end) {
                pos = end;
                return new byte[0];
            }
            byte[] out = new byte[len];
            System.arraycopy(buf, pos, out, 0, len);
            pos += len;
            return out;
        }

        String readString() {
            byte[] b = readBytes();
            return new String(b, StandardCharsets.UTF_8);
        }

        void skipField(int wireType) {
            switch (wireType) {
                case WIRE_VARINT:
                    readVarint();
                    break;
                case WIRE_FIXED64:
                    pos = Math.min(end, pos + 8);
                    break;
                case WIRE_DELIMITED: {
                    int len = (int) readVarint();
                    pos = (len < 0 || pos + len > end) ? end : pos + len;
                    break;
                }
                case WIRE_FIXED32:
                    pos = Math.min(end, pos + 4);
                    break;
                default:
                    pos = end;
                    break;
            }
        }
    }

    // ---- Encoders ----

    static byte[] encodeMsgTag(int token, int type, int id, int error) {
        Writer w = new Writer();
        w.writeFixed32Field(1, token);
        w.writeVarintField(2, type);
        w.writeVarintField(3, id);
        w.writeVarintField(4, error);
        return w.toByteArray();
    }

    static byte[] encodeDial(String address, int clir, int callType, int callDomain, int presentation) {
        Writer details = new Writer();
        details.writeVarintField(1, callType);
        details.writeVarintField(2, callDomain);

        Writer w = new Writer();
        w.writeStringField(1, address);
        if (clir != 0) {
            w.writeFixed32Field(2, clir);
        }
        w.writeBytesField(3, details.toByteArray());
        w.writeVarintField(4, presentation);
        return w.toByteArray();
    }

    static byte[] encodeAnswer(int callType, int presentation) {
        Writer w = new Writer();
        w.writeVarintField(1, callType);
        w.writeVarintField(4, presentation);
        return w.toByteArray();
    }

    static byte[] encodeHangup(int connIndex, boolean multiParty, int failCause) {
        Writer w = new Writer();
        w.writeFixed32Field(1, connIndex);
        w.writeVarintField(2, multiParty ? 1 : 0);
        if (failCause > 0) {
            Writer fc = new Writer();
            fc.writeVarintField(1, failCause);
            w.writeBytesField(5, fc.toByteArray());
        }
        return w.toByteArray();
    }

    static byte[] encodeDtmf(String dtmf) {
        Writer w = new Writer();
        w.writeStringField(1, dtmf);
        return w.toByteArray();
    }

    static byte[] encodeHoldOrResume(int callId) {
        Writer w = new Writer();
        w.writeFixed32Field(1, callId);
        return w.toByteArray();
    }

    static byte[] encodeSwitchCalls(int callType) {
        Writer w = new Writer();
        w.writeVarintField(1, callType);
        return w.toByteArray();
    }

    static byte[] encodeRegState(int state) {
        Writer w = new Writer();
        w.writeVarintField(1, state);
        return w.toByteArray();
    }

    static byte[] encodeSetServiceStatus(int callType, int networkMode, int status) {
        Writer ats = new Writer();
        ats.writeVarintField(1, networkMode);
        ats.writeVarintField(2, status);

        Writer info = new Writer();
        info.writeVarintField(1, 1); // isValid = true
        info.writeVarintField(3, callType);
        info.writeVarintField(4, status);
        info.writeBytesField(7, ats.toByteArray());
        return info.toByteArray();
    }

    // ---- Decoders ----

    static MsgTag decodeMsgTag(byte[] buf, int off, int len) {
        MsgTag tag = new MsgTag();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_FIXED32) {
                tag.token = r.readFixed32();
            } else if (fn == 1 && wt == WIRE_VARINT) {
                tag.token = (int) r.readVarint();
            } else if (fn == 2 && wt == WIRE_VARINT) {
                tag.type = (int) r.readVarint();
            } else if (fn == 3 && wt == WIRE_VARINT) {
                tag.id = (int) r.readVarint();
            } else if (fn == 4 && wt == WIRE_VARINT) {
                tag.error = (int) r.readVarint();
            } else {
                r.skipField(wt);
            }
        }
        return tag;
    }

    static Registration decodeRegistration(byte[] buf, int off, int len) {
        Registration reg = new Registration();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                reg.state = (int) r.readVarint();
                reg.hasState = true;
            } else if (fn == 2 && wt == WIRE_FIXED32) {
                reg.errorCode = r.readFixed32();
            } else if (fn == 3 && wt == WIRE_DELIMITED) {
                reg.errorMessage = r.readString();
            } else if (fn == 4 && wt == WIRE_VARINT) {
                reg.radioTech = (int) r.readVarint();
                reg.hasRadioTech = true;
            } else {
                r.skipField(wt);
            }
        }
        return reg;
    }

    static List<SrvInfo> decodeSrvStatusList(byte[] buf, int off, int len) {
        List<SrvInfo> list = new ArrayList<>();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 2 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                list.add(decodeSrvInfo(sub, 0, sub.length));
            } else {
                r.skipField(wt);
            }
        }
        return list;
    }

    private static SrvInfo decodeSrvInfo(byte[] buf, int off, int len) {
        SrvInfo info = new SrvInfo();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                info.isValid = r.readVarint() != 0;
            } else if (fn == 2 && wt == WIRE_VARINT) {
                info.type = (int) r.readVarint();
            } else if (fn == 3 && wt == WIRE_VARINT) {
                info.callType = (int) r.readVarint();
            } else if (fn == 4 && wt == WIRE_VARINT) {
                info.status = (int) r.readVarint();
            } else if (fn == 7 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                info.accTechStatus.add(decodeAccessTechStatus(sub, 0, sub.length));
            } else {
                r.skipField(wt);
            }
        }
        return info;
    }

    private static AccessTechStatus decodeAccessTechStatus(byte[] buf, int off, int len) {
        AccessTechStatus ats = new AccessTechStatus();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                ats.networkMode = (int) r.readVarint();
            } else if (fn == 2 && wt == WIRE_VARINT) {
                ats.status = (int) r.readVarint();
            } else if (fn == 3 && wt == WIRE_FIXED32) {
                ats.restrictionCause = r.readFixed32();
            } else if (fn == 4 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                ats.registered = decodeRegistration(sub, 0, sub.length);
            } else {
                r.skipField(wt);
            }
        }
        return ats;
    }

    static List<CallInfo> decodeCallList(byte[] buf, int off, int len) {
        List<CallInfo> list = new ArrayList<>();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 2 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                list.add(decodeCall(sub, 0, sub.length));
            } else {
                r.skipField(wt);
            }
        }
        return list;
    }

    private static CallInfo decodeCall(byte[] buf, int off, int len) {
        CallInfo c = new CallInfo();
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                c.state = (int) r.readVarint();
            } else if (fn == 2 && wt == WIRE_FIXED32) {
                c.index = r.readFixed32();
            } else if (fn == 3 && wt == WIRE_FIXED32) {
                c.toa = r.readFixed32();
            } else if (fn == 4 && wt == WIRE_VARINT) {
                c.isMpty = r.readVarint() != 0;
            } else if (fn == 5 && wt == WIRE_VARINT) {
                c.isMt = r.readVarint() != 0;
            } else if (fn == 7 && wt == WIRE_VARINT) {
                c.isVoice = r.readVarint() != 0;
            } else if (fn == 9 && wt == WIRE_DELIMITED) {
                c.number = r.readString();
            } else if (fn == 10 && wt == WIRE_FIXED32) {
                c.numberPresentation = r.readFixed32();
            } else if (fn == 11 && wt == WIRE_DELIMITED) {
                c.name = r.readString();
            } else if (fn == 12 && wt == WIRE_FIXED32) {
                c.namePresentation = r.readFixed32();
            } else if (fn == 13 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                decodeCallDetails(sub, 0, sub.length, c);
            } else if (fn == 14 && wt == WIRE_DELIMITED) {
                byte[] sub = r.readBytes();
                decodeCallFailCause(sub, 0, sub.length, c);
            } else {
                r.skipField(wt);
            }
        }
        return c;
    }

    private static void decodeCallDetails(byte[] buf, int off, int len, CallInfo c) {
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                c.callType = (int) r.readVarint();
            } else if (fn == 2 && wt == WIRE_VARINT) {
                c.callDomain = (int) r.readVarint();
            } else {
                r.skipField(wt);
            }
        }
    }

    private static void decodeCallFailCause(byte[] buf, int off, int len, CallInfo c) {
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                c.failCause = (int) r.readVarint();
            } else if (fn == 3 && wt == WIRE_DELIMITED) {
                c.networkErrorString = r.readString();
            } else {
                r.skipField(wt);
            }
        }
    }

    static int decodeRingBackTone(byte[] buf, int off, int len) {
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                return (int) r.readVarint();
            } else {
                r.skipField(wt);
            }
        }
        return 0;
    }

    static int decodeLastFailCause(byte[] buf, int off, int len) {
        Reader r = new Reader(buf, off, len);
        while (r.hasMore()) {
            int t = r.readTag();
            int fn = t >>> 3;
            int wt = t & 0x7;
            if (fn == 1 && wt == WIRE_VARINT) {
                return (int) r.readVarint();
            } else {
                r.skipField(wt);
            }
        }
        return 0;
    }
}
