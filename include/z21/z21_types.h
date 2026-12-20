/**
 * @file z21_types.h
 * @brief Tipi di dato condivisi: codici di errore, enum e strutture degli eventi.
 *
 * Questi tipi sono il "vocabolario" comune fra il codec (che trasforma byte
 * in strutture e viceversa) e il client (che li riceve dalla rete e li
 * consegna all'applicazione tramite callback). Non dipendono dalla rete,
 * quindi possono essere usati anche in test o in un ponte WebSocket che
 * serializza gli eventi in JSON.
 */
#ifndef Z21_TYPES_H
#define Z21_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------ */
/* Errori                                                                    */
/* ------------------------------------------------------------------------ */

/**
 * Codici di ritorno. Convenzione di tutta la libreria:
 * - valore >= 0  -> successo (le funzioni di encode ritornano i byte scritti);
 * - valore < 0   -> uno di questi errori.
 */
typedef enum z21_err {
    Z21_OK                   =  0,
    Z21_ERR_INVALID_ARG      = -1,  /**< parametro fuori range o puntatore NULL */
    Z21_ERR_BUFFER_TOO_SMALL = -2,  /**< il buffer di uscita non basta */
    Z21_ERR_MALFORMED        = -3,  /**< dataset troncato o DataLen incoerente */
    Z21_ERR_CHECKSUM         = -4,  /**< XOR del messaggio X-BUS non valido */
    Z21_ERR_SOCKET           = -5,  /**< errore del sistema operativo sul socket */
    Z21_ERR_RESOLVE          = -6,  /**< host non risolvibile */
    Z21_ERR_WOULD_BLOCK      = -7,  /**< nessun dato disponibile (socket non bloccante) */
    Z21_ERR_NO_MEMORY        = -8,  /**< malloc fallita */
    Z21_ERR_UNSUPPORTED      = -9   /**< funzione non disponibile su questa piattaforma */
} z21_err_t;

/** Descrizione testuale (statica, in inglese) di un codice di errore. */
const char *z21_strerror(int err);

/* ------------------------------------------------------------------------ */
/* Locomotive                                                                */
/* ------------------------------------------------------------------------ */

/** Numero di passi di velocità (spec. 4.2). */
typedef enum z21_speed_steps {
    Z21_SPEED_STEPS_14  = 14,
    Z21_SPEED_STEPS_28  = 28,
    Z21_SPEED_STEPS_128 = 128   /**< 126 passi utili + stop + e-stop */
} z21_speed_steps_t;

/**
 * Valore speciale per il parametro @c speed di z21_set_loco_drive():
 * invia il passo "E-Stop" (arresto immediato) nel comando di guida.
 * Funziona anche con firmware precedenti alla 1.43, a differenza di
 * LAN_X_SET_LOCO_E_STOP.
 */
#define Z21_SPEED_EMERGENCY_STOP 0xFFu

/** Azione su una funzione della loco (spec. 4.3.1, bit TT). */
typedef enum z21_fn_action {
    Z21_FN_OFF    = 0,
    Z21_FN_ON     = 1,
    Z21_FN_TOGGLE = 2
} z21_fn_action_t;

/** Formato di uscita (spec. 3.1 / 3.3). */
typedef enum z21_output_format {
    Z21_FORMAT_DCC = 0,
    Z21_FORMAT_MM  = 1
} z21_output_format_t;

/**
 * Stato di una locomotiva, decodificato da LAN_X_LOCO_INFO (spec. 4.4).
 *
 * @c speed è il passo LOGICO: 0 = fermo, 1..(speed_steps-2 o 126) = marcia.
 * La libreria si occupa della codifica "strana" dei passi DCC 14/28/128,
 * così l'interfaccia grafica può ragionare con numeri lineari.
 */
typedef struct z21_loco_info {
    uint16_t          address;         /**< indirizzo loco 1..10239 */
    z21_speed_steps_t speed_steps;     /**< 14, 28 o 128 */
    bool              forward;         /**< true = avanti */
    uint8_t           speed;           /**< passo logico (0 = stop) */
    bool              emergency_stop;  /**< il decoder è in E-Stop */
    bool              busy;            /**< controllata da un altro palmare X-BUS */
    bool              is_mm;           /**< formato Motorola (FW >= 1.43) */
    bool              double_traction; /**< in doppia trazione */
    bool              smartsearch;     /**< flag Smartsearch */
    uint32_t          functions;       /**< bit n = funzione Fn (F0..F31) */
    uint8_t           function_count;  /**< quante funzioni sono valide: 29 (F0-F28) o 32 */
} z21_loco_info_t;

/* ------------------------------------------------------------------------ */
/* Sistema                                                                   */
/* ------------------------------------------------------------------------ */

/** Stato di sistema (spec. 2.18 LAN_SYSTEMSTATE_DATACHANGED). */
typedef struct z21_system_state {
    int16_t  main_current_ma;          /**< corrente binario principale */
    int16_t  prog_current_ma;          /**< corrente binario di programmazione */
    int16_t  filtered_main_current_ma; /**< corrente principale filtrata */
    int16_t  temperature_c;            /**< temperatura interna */
    uint16_t supply_voltage_mv;        /**< tensione di alimentazione */
    uint16_t vcc_voltage_mv;           /**< tensione interna (= binario) */
    uint8_t  central_state;            /**< bitmask Z21_CS_* */
    uint8_t  central_state_ex;         /**< bitmask Z21_CSE_* */
    uint8_t  capabilities;             /**< bitmask Z21_CAP_* (0 su FW vecchi) */
} z21_system_state_t;

/** Versione firmware decodificata dal BCD (es. 1.43 -> major 1, minor 43). */
typedef struct z21_version {
    uint8_t major;
    uint8_t minor;
} z21_version_t;

/** Risposta a LAN_GET_HWINFO (spec. 2.20). */
typedef struct z21_hw_info {
    uint32_t      hw_type;   /**< Z21_HWT_* */
    z21_version_t firmware;
} z21_hw_info_t;

/** Risposta a LAN_X_GET_VERSION (spec. 2.3). */
typedef struct z21_xbus_version {
    uint8_t xbus_version;    /**< es. 0x30 = V3.0 */
    uint8_t command_station; /**< 0x12 = famiglia Z21 */
} z21_xbus_version_t;

/* ------------------------------------------------------------------------ */
/* Accessori                                                                 */
/* ------------------------------------------------------------------------ */

/** Posizione di uno scambio (spec. 5.3, bit ZZ). */
typedef enum z21_turnout_state {
    Z21_TURNOUT_UNKNOWN  = 0,  /**< non ancora commutato */
    Z21_TURNOUT_OUTPUT_1 = 1,  /**< posizione P=0 */
    Z21_TURNOUT_OUTPUT_2 = 2,  /**< posizione P=1 */
    Z21_TURNOUT_INVALID  = 3
} z21_turnout_state_t;

/** LAN_X_TURNOUT_INFO (spec. 5.3). Indirizzo da 0 come sul protocollo. */
typedef struct z21_turnout_info {
    uint16_t            address;
    z21_turnout_state_t state;
} z21_turnout_info_t;

/** Risposta a LAN_GET_LOCOMODE / LAN_GET_TURNOUTMODE (spec. 3.1 / 3.3). */
typedef struct z21_mode_info {
    uint16_t            address;
    z21_output_format_t format;
} z21_mode_info_t;

/* ------------------------------------------------------------------------ */
/* Eventi                                                                    */
/* ------------------------------------------------------------------------ */

/**
 * Tipo di evento prodotto dalla decodifica di un dataset in arrivo.
 * Un evento corrisponde sempre a UN dataset (un datagramma UDP può
 * contenerne diversi e generare quindi più eventi).
 */
typedef enum z21_event_type {
    Z21_EVT_UNHANDLED = 0,       /**< dataset valido ma non (ancora) interpretato: vedi raw */
    Z21_EVT_MALFORMED,           /**< dataset non valido (lunghezza/XOR): vedi error e raw */

    /* Sistema */
    Z21_EVT_SERIAL_NUMBER,       /**< data.serial_number */
    Z21_EVT_HW_INFO,             /**< data.hw_info */
    Z21_EVT_CODE,                /**< data.code (Z21_CODE_*) */
    Z21_EVT_XBUS_VERSION,        /**< data.xbus_version */
    Z21_EVT_FIRMWARE_VERSION,    /**< data.firmware */
    Z21_EVT_BROADCAST_FLAGS,     /**< data.broadcast_flags */
    Z21_EVT_STATUS,              /**< data.central_state (risposta a GET_STATUS) */
    Z21_EVT_SYSTEM_STATE,        /**< data.system_state */

    /* Broadcast di binario (flag Z21_BC_DRIVING_SWITCHING) */
    Z21_EVT_TRACK_POWER_OFF,
    Z21_EVT_TRACK_POWER_ON,
    Z21_EVT_PROGRAMMING_MODE,
    Z21_EVT_SHORT_CIRCUIT,
    Z21_EVT_STOPPED,             /**< arresto di emergenza attivo */
    Z21_EVT_UNKNOWN_COMMAND,     /**< la Z21 non ha capito un nostro comando */

    /* Guida e accessori */
    Z21_EVT_LOCO_INFO,           /**< data.loco_info */
    Z21_EVT_TURNOUT_INFO,        /**< data.turnout_info */
    Z21_EVT_LOCO_MODE,           /**< data.mode_info */
    Z21_EVT_TURNOUT_MODE         /**< data.mode_info */
} z21_event_type_t;

/**
 * Evento decodificato. Il campo valido della union dipende da @c type.
 *
 * @c header e @c raw sono sempre valorizzati: chi vuole gestire comandi non
 * ancora supportati dalla libreria (R-Bus, RailCom, LocoNet...) può leggere
 * i byte grezzi del dataset. ATTENZIONE: @c raw punta al buffer di ricezione
 * ed è valido solo durante la chiamata del callback.
 */
typedef struct z21_event {
    z21_event_type_t type;
    uint16_t         header;   /**< Header LAN del dataset */
    const uint8_t   *raw;      /**< dataset completo (DataLen incluso) */
    size_t           raw_len;
    int              error;    /**< per Z21_EVT_MALFORMED: codice z21_err_t */
    union {
        uint32_t           serial_number;
        uint32_t           broadcast_flags;
        uint8_t            code;
        uint8_t            central_state;
        z21_hw_info_t      hw_info;
        z21_xbus_version_t xbus_version;
        z21_version_t      firmware;
        z21_system_state_t system_state;
        z21_loco_info_t    loco_info;
        z21_turnout_info_t turnout_info;
        z21_mode_info_t    mode_info;
    } data;
} z21_event_t;

/** Nome leggibile del tipo di evento (utile per log e per il ponte JSON). */
const char *z21_event_type_name(z21_event_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* Z21_TYPES_H */
