/**
 * @file z21_strings.c
 * @brief Nomi testuali di errori ed eventi (per log e serializzazione JSON).
 */
#include "z21/z21_types.h"

const char *z21_strerror(int err)
{
    switch (err) {
    case Z21_OK:                   return "ok";
    case Z21_ERR_INVALID_ARG:      return "invalid argument";
    case Z21_ERR_BUFFER_TOO_SMALL: return "buffer too small";
    case Z21_ERR_MALFORMED:        return "malformed dataset";
    case Z21_ERR_CHECKSUM:         return "x-bus checksum mismatch";
    case Z21_ERR_SOCKET:           return "socket error";
    case Z21_ERR_RESOLVE:          return "cannot resolve host";
    case Z21_ERR_WOULD_BLOCK:      return "would block";
    case Z21_ERR_NO_MEMORY:        return "out of memory";
    case Z21_ERR_UNSUPPORTED:      return "unsupported";
    default:                       return err >= 0 ? "ok" : "unknown error";
    }
}

const char *z21_event_type_name(z21_event_type_t type)
{
    switch (type) {
    case Z21_EVT_UNHANDLED:        return "unhandled";
    case Z21_EVT_MALFORMED:        return "malformed";
    case Z21_EVT_SERIAL_NUMBER:    return "serial_number";
    case Z21_EVT_HW_INFO:          return "hw_info";
    case Z21_EVT_CODE:             return "code";
    case Z21_EVT_XBUS_VERSION:     return "xbus_version";
    case Z21_EVT_FIRMWARE_VERSION: return "firmware_version";
    case Z21_EVT_BROADCAST_FLAGS:  return "broadcast_flags";
    case Z21_EVT_STATUS:           return "status";
    case Z21_EVT_SYSTEM_STATE:     return "system_state";
    case Z21_EVT_TRACK_POWER_OFF:  return "track_power_off";
    case Z21_EVT_TRACK_POWER_ON:   return "track_power_on";
    case Z21_EVT_PROGRAMMING_MODE: return "programming_mode";
    case Z21_EVT_SHORT_CIRCUIT:    return "short_circuit";
    case Z21_EVT_STOPPED:          return "stopped";
    case Z21_EVT_UNKNOWN_COMMAND:  return "unknown_command";
    case Z21_EVT_LOCO_INFO:        return "loco_info";
    case Z21_EVT_TURNOUT_INFO:     return "turnout_info";
    case Z21_EVT_LOCO_MODE:        return "loco_mode";
    case Z21_EVT_TURNOUT_MODE:     return "turnout_mode";
    }
    return "?";
}
