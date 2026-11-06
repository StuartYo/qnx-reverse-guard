/* syntax-check stub, NOT the real header */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <time.h>
typedef long rcvid_t; struct _msg_info; struct sigevent;
struct _pulse { uint16_t type; uint16_t subtype; int8_t code; uint8_t zero[3]; union { int sival_int; void *sival_ptr; long sival_long; } value; int scoid; };
#define _PULSE_CODE_MINAVAIL 0
#define _PULSE_CODE_DISCONNECT (-33)
#define _PULSE_CODE_UNBLOCK (-32)
#define _NTO_TIMEOUT_RECEIVE (1 << 2)
rcvid_t MsgReceive(int, void*, size_t, struct _msg_info*); int MsgReply(rcvid_t, long, const void*, size_t);
int MsgError(rcvid_t, int); long MsgSend(int, const void*, size_t, void*, size_t);
int MsgSendPulse(int, int, int, long); int ConnectDetach(int);
int TimerTimeout(clockid_t, int, const struct sigevent*, const uint64_t*, uint64_t*);
