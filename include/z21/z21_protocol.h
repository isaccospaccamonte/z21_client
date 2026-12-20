/**
 * @file z21_protocol.h
 * @brief Costanti del protocollo Z21 LAN (Roco/Fleischmann).
 *
 * Tutti i valori sono presi dalla "Z21 LAN Protocol Specification",
 * versione 1.13 en (06.11.2023). Il numero di sezione della specifica è
 * riportato accanto a ogni costante, così da poter risalire velocemente
 * alla documentazione originale.
 *
 * ## Come è fatto un pacchetto Z21 (spec. 1.2)
 *
 * Ogni messaggio (il protocollo lo chiama "dataset") ha questa forma:
 *
 *     +-----------+-----------+-------------------+
 *     | DataLen   | Header    | Data              |
 *     | 2 byte LE | 2 byte LE | n byte            |
 *     +-----------+-----------+-------------------+
 *
 * - DataLen è la lunghezza TOTALE del dataset (2 + 2 + n), little endian.
 * - Header identifica il comando (es. 0x0010 = LAN_GET_SERIAL_NUMBER).
 * - Un singolo datagramma UDP può contenere più dataset concatenati
 *   (spec. 1.3): il ricevitore deve sempre "affettarli" usando DataLen.
 *
 * ## Tunneling X-BUS (spec. 1.2.2)
 *
 * I comandi con Header 0x40 (LAN_X_...) trasportano dentro Data un
 * messaggio in formato X-BUS:
 *
 *     X-Header | DB0 | DB1 | ... | XOR
 *
 * dove XOR è lo XOR di tutti i byte da X-Header fino all'ultimo DB.
 *
 * Questo file contiene solo costanti: nessuna funzione, nessuna dipendenza.
 */
#ifndef Z21_PROTOCOL_H
#define Z21_PROTOCOL_H

/* ------------------------------------------------------------------------ */
/* Trasporto                                                                */
/* ------------------------------------------------------------------------ */

/** Porta UDP primaria della centralina (spec. 1.1). */
#define Z21_DEFAULT_PORT          21105
/** Porta UDP alternativa (spec. 1.1). */
#define Z21_ALT_PORT              21106
/** Indirizzo IP di fabbrica della Z21 (non indicato nella spec.: valore noto di fabbrica). */
#define Z21_DEFAULT_HOST          "192.168.0.111"
/** Payload UDP massimo: MTU Ethernet 1500 - IPv4 20 - UDP 8 (spec. 1.3). */
#define Z21_MAX_UDP_PAYLOAD       1472
/** Lunghezza minima di un dataset: DataLen (2) + Header (2). */
#define Z21_DATASET_MIN_LEN       4
/**
 * La Z21 rimuove un client che non comunica per un minuto (spec. 1.1).
 * Il client invia un keepalive con un margine ampio.
 */
#define Z21_CLIENT_TIMEOUT_MS     60000u
#define Z21_KEEPALIVE_DEFAULT_MS  30000u

/* ------------------------------------------------------------------------ */
/* Header LAN (secondo campo del dataset)                                   */
/* ------------------------------------------------------------------------ */

#define Z21_LAN_GET_SERIAL_NUMBER         0x0010 /**< 2.1  */
#define Z21_LAN_GET_CODE                  0x0018 /**< 2.21 */
#define Z21_LAN_GET_HWINFO                0x001A /**< 2.20 */
#define Z21_LAN_LOGOFF                    0x0030 /**< 2.2  */
#define Z21_LAN_X                         0x0040 /**< 1.2.2 tunneling X-BUS */
#define Z21_LAN_SET_BROADCASTFLAGS        0x0050 /**< 2.16 */
#define Z21_LAN_GET_BROADCASTFLAGS        0x0051 /**< 2.17 */
#define Z21_LAN_GET_LOCOMODE              0x0060 /**< 3.1  */
#define Z21_LAN_SET_LOCOMODE              0x0061 /**< 3.2  */
#define Z21_LAN_GET_TURNOUTMODE           0x0070 /**< 3.3  */
#define Z21_LAN_SET_TURNOUTMODE           0x0071 /**< 3.4  */
#define Z21_LAN_RMBUS_DATACHANGED         0x0080 /**< 7.1  */
#define Z21_LAN_RMBUS_GETDATA             0x0081 /**< 7.2  */
#define Z21_LAN_RMBUS_PROGRAMMODULE       0x0082 /**< 7.3  */
#define Z21_LAN_SYSTEMSTATE_DATACHANGED   0x0084 /**< 2.18 */
#define Z21_LAN_SYSTEMSTATE_GETDATA       0x0085 /**< 2.19 */
#define Z21_LAN_RAILCOM_DATACHANGED       0x0088 /**< 8.1  */
#define Z21_LAN_RAILCOM_GETDATA           0x0089 /**< 8.2  */
#define Z21_LAN_LOCONET_Z21_RX            0x00A0 /**< 9.1  */
#define Z21_LAN_LOCONET_Z21_TX            0x00A1 /**< 9.2  */
#define Z21_LAN_LOCONET_FROM_LAN          0x00A2 /**< 9.3  */
#define Z21_LAN_LOCONET_DISPATCH_ADDR     0x00A3 /**< 9.4  */
#define Z21_LAN_LOCONET_DETECTOR          0x00A4 /**< 9.5  */
#define Z21_LAN_CAN_DETECTOR              0x00C4 /**< 10.1 */
#define Z21_LAN_FAST_CLOCK_DATA           0x00CD /**< 12.2 */

/* ------------------------------------------------------------------------ */
/* X-Header (primo byte dentro Data quando Header == 0x40)                 */
/* ------------------------------------------------------------------------ */

/* --- Richieste client -> Z21 --- */
#define Z21_X_GET_VERSION_HDR      0x21 /**< 2.3/2.4/2.5/2.6 seguito da DB0 */
#define Z21_X_GET_VERSION_DB0      0x21 /**< 2.3  LAN_X_GET_VERSION */
#define Z21_X_GET_STATUS_DB0       0x24 /**< 2.4  LAN_X_GET_STATUS */
#define Z21_X_TRACK_POWER_OFF_DB0  0x80 /**< 2.5  LAN_X_SET_TRACK_POWER_OFF */
#define Z21_X_TRACK_POWER_ON_DB0   0x81 /**< 2.6  LAN_X_SET_TRACK_POWER_ON */
#define Z21_X_SET_STOP             0x80 /**< 2.13 LAN_X_SET_STOP (senza DB) */
#define Z21_X_GET_FIRMWARE_HDR     0xF1 /**< 2.15 LAN_X_GET_FIRMWARE_VERSION */
#define Z21_X_GET_FIRMWARE_DB0     0x0A
#define Z21_X_GET_TURNOUT_INFO     0x43 /**< 5.1  */
#define Z21_X_SET_TURNOUT          0x53 /**< 5.2  */
#define Z21_X_SET_LOCO_E_STOP      0x92 /**< 4.5  (FW >= 1.43) */
#define Z21_X_GET_LOCO_INFO_HDR    0xE3 /**< 4.1 / 4.6 */
#define Z21_X_GET_LOCO_INFO_DB0    0xF0 /**< 4.1  LAN_X_GET_LOCO_INFO */
#define Z21_X_PURGE_LOCO_DB0       0x44 /**< 4.6  LAN_X_PURGE_LOCO (FW >= 1.43) */
#define Z21_X_SET_LOCO_HDR         0xE4 /**< 4.2 / 4.3 */
#define Z21_X_SET_LOCO_DRIVE_DB0   0x10 /**< 4.2  OR con il codice speed steps */
#define Z21_X_SET_LOCO_FUNCTION_DB0 0xF8 /**< 4.3.1 */

/* --- Risposte e broadcast Z21 -> client --- */
#define Z21_X_BC_HDR               0x61 /**< 2.7..2.11, seguito da DB0 */
#define Z21_X_BC_TRACK_POWER_OFF   0x00 /**< 2.7  */
#define Z21_X_BC_TRACK_POWER_ON    0x01 /**< 2.8  */
#define Z21_X_BC_PROGRAMMING_MODE  0x02 /**< 2.9  */
#define Z21_X_BC_TRACK_SHORT       0x08 /**< 2.10 */
#define Z21_X_CV_NACK_SC           0x12 /**< 6.3  */
#define Z21_X_CV_NACK              0x13 /**< 6.4  */
#define Z21_X_UNKNOWN_COMMAND      0x82 /**< 2.11 */
#define Z21_X_STATUS_CHANGED_HDR   0x62 /**< 2.12 */
#define Z21_X_STATUS_CHANGED_DB0   0x22
#define Z21_X_VERSION_HDR          0x63 /**< 2.3  risposta */
#define Z21_X_VERSION_DB0          0x21
#define Z21_X_CV_RESULT_HDR        0x64 /**< 6.5  */
#define Z21_X_CV_RESULT_DB0        0x14
#define Z21_X_BC_STOPPED_HDR       0x81 /**< 2.14 */
#define Z21_X_BC_STOPPED_DB0       0x00
#define Z21_X_TURNOUT_INFO         0x43 /**< 5.3  (stesso X-Header della richiesta) */
#define Z21_X_LOCO_INFO            0xEF /**< 4.4  */
#define Z21_X_FIRMWARE_VERSION_HDR 0xF3 /**< 2.15 risposta */
#define Z21_X_FIRMWARE_VERSION_DB0 0x0A

/* ------------------------------------------------------------------------ */
/* Broadcast flags (spec. 2.16) — combinabili in OR                          */
/* ------------------------------------------------------------------------ */

/** Messaggi di guida/scambi: power on/off, stop, corto, LOCO_INFO, TURNOUT_INFO. */
#define Z21_BC_DRIVING_SWITCHING     0x00000001u
/** Cambiamenti dei moduli di retroazione R-Bus (LAN_RMBUS_DATACHANGED). */
#define Z21_BC_RBUS                  0x00000002u
/** Dati RailCom delle locomotive sottoscritte. */
#define Z21_BC_RAILCOM               0x00000004u
/** Fast clock (FW >= 1.43). */
#define Z21_BC_FAST_CLOCK            0x00000010u
/** Stato di sistema (LAN_SYSTEMSTATE_DATACHANGED): correnti, tensioni, temperatura. */
#define Z21_BC_SYSTEM_STATE          0x00000100u
/** LOCO_INFO di TUTTE le loco modificate, senza sottoscrizione (solo software PC!). */
#define Z21_BC_ALL_LOCO_INFO         0x00010000u
/** Stato booster CAN (FW >= 1.41). */
#define Z21_BC_CAN_BOOSTER           0x00020000u
/** RailCom di tutte le loco (FW >= 1.29, solo software PC!). */
#define Z21_BC_ALL_RAILCOM           0x00040000u
/** Rilevatori di occupazione CAN (FW >= 1.30). */
#define Z21_BC_CAN_DETECTOR          0x00080000u
/** Inoltro messaggi LocoNet generici (FW >= 1.20). */
#define Z21_BC_LOCONET               0x01000000u
/** Inoltro messaggi LocoNet relativi alle loco. */
#define Z21_BC_LOCONET_LOCO          0x02000000u
/** Inoltro messaggi LocoNet relativi agli scambi. */
#define Z21_BC_LOCONET_SWITCH        0x04000000u
/** Rilevatori di occupazione LocoNet (FW >= 1.22). */
#define Z21_BC_LOCONET_DETECTOR      0x08000000u

/* ------------------------------------------------------------------------ */
/* Bitmask di stato (spec. 2.12 e 2.18)                                      */
/* ------------------------------------------------------------------------ */

/* CentralState */
#define Z21_CS_EMERGENCY_STOP        0x01
#define Z21_CS_TRACK_VOLTAGE_OFF     0x02
#define Z21_CS_SHORT_CIRCUIT         0x04
#define Z21_CS_PROGRAMMING_MODE      0x20

/* CentralStateEx */
#define Z21_CSE_HIGH_TEMPERATURE     0x01
#define Z21_CSE_POWER_LOST           0x02
#define Z21_CSE_SHORT_EXTERNAL       0x04
#define Z21_CSE_SHORT_INTERNAL       0x08
#define Z21_CSE_RCN213               0x20

/* Capabilities (FW >= 1.42; 0 = firmware vecchio, non interpretare) */
#define Z21_CAP_DCC                  0x01
#define Z21_CAP_MM                   0x02
#define Z21_CAP_RAILCOM              0x08
#define Z21_CAP_LOCO_CMDS            0x10
#define Z21_CAP_ACCESSORY_CMDS       0x20
#define Z21_CAP_DETECTOR_CMDS        0x40
#define Z21_CAP_NEEDS_UNLOCK_CODE    0x80

/* ------------------------------------------------------------------------ */
/* Tipi hardware (spec. 2.20)                                                */
/* ------------------------------------------------------------------------ */

#define Z21_HWT_Z21_OLD              0x00000200u
#define Z21_HWT_Z21_NEW              0x00000201u
#define Z21_HWT_SMARTRAIL            0x00000202u
#define Z21_HWT_Z21_SMALL            0x00000203u
#define Z21_HWT_Z21_START            0x00000204u
#define Z21_HWT_SINGLE_BOOSTER       0x00000205u
#define Z21_HWT_DUAL_BOOSTER         0x00000206u
#define Z21_HWT_Z21_XL               0x00000211u
#define Z21_HWT_XL_BOOSTER           0x00000212u
#define Z21_HWT_SWITCH_DECODER       0x00000301u
#define Z21_HWT_SIGNAL_DECODER       0x00000302u

/* ------------------------------------------------------------------------ */
/* Codici di blocco funzioni (spec. 2.21)                                    */
/* ------------------------------------------------------------------------ */

#define Z21_CODE_NO_LOCK             0x00
#define Z21_CODE_START_LOCKED        0x01
#define Z21_CODE_START_UNLOCKED      0x02

/* ------------------------------------------------------------------------ */
/* Indirizzi                                                                 */
/* ------------------------------------------------------------------------ */

/**
 * Indirizzo loco massimo. La spec. codifica l'indirizzo su 14 bit
 * ((MSB & 0x3F) << 8 | LSB); 10239 è il massimo DCC esteso usato dalle
 * app Roco. ATTENZIONE: valore scelto da noi, non scritto nella spec.
 */
#define Z21_LOCO_ADDR_MAX            10239u
/** Le loco con indirizzo >= 128 richiedono i due bit alti di Adr_MSB a 1 (spec. 4.1). */
#define Z21_LOCO_ADDR_LONG_MIN       128u

#endif /* Z21_PROTOCOL_H */
