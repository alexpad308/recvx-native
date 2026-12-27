#ifndef RECVX_HOST_RESULT_H
#define RECVX_HOST_RESULT_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RecvxHostResult
{
    RECVX_HOST_OK = 0,
    RECVX_HOST_REQUIRED = 1,
    RECVX_HOST_MALFORMED = 2,
    RECVX_HOST_UNSUPPORTED = 3,
    RECVX_HOST_BUDGET_EXHAUSTED = 4
} RecvxHostResult;

#ifdef __cplusplus
}
#endif

#endif
