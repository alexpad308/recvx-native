#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RecvxFault {
    RECVX_FAULT_HEARTBEAT_DEVICE,
    RECVX_FAULT_HEARTBEAT_START,
    RECVX_FAULT_PAD_QUERY,
    RECVX_FAULT_PAD_WRITE,
    RECVX_FAULT_CONTROLLER_READ,
    RECVX_FAULT_DEFAULT_LOG,
    RECVX_FAULT_AUDIO_MATRIX,
    RECVX_FAULT_CARD_SORT,
    RECVX_FAULT_STATE_WORKER,
    RECVX_FAULT_STATE_READ,
    RECVX_FAULT_STATE_WRITE,
    RECVX_FAULT_STATE_BUFFER,
    RECVX_FAULT_STARTUP_LOAD,
    RECVX_FAULT_STATE_APPLY,
    RECVX_FAULT_TITLE_RESTART,
    RECVX_FAULT_ROOM_FRAME,
    RECVX_FAULT_RETIREMENT,
    RECVX_FAULT_REQUIRED,
    RECVX_FAULT_COUNT
} RecvxFault;

typedef enum RecvxFaultAction {
    RECVX_FAULT_OMIT = 0,
    RECVX_FAULT_FALLBACK = 1,
    RECVX_FAULT_CANCEL = 2,
    RECVX_FAULT_RETURN_TITLE = 3,
    RECVX_FAULT_STOP = 4
} RecvxFaultAction;

typedef void (*RecvxFaultSink)(RecvxFault id, const char *boundary,
    RecvxFaultAction level, RecvxFaultAction action, unsigned detail);
void recvx_fault_bind(int smoke, RecvxFaultSink sink);
RecvxFaultAction recvx_fault_decide(RecvxFault id, unsigned detail);

#ifdef __cplusplus
}
#endif
