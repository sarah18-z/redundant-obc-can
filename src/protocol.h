#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

/* ===== Identifiants CAN (plus petit = plus prioritaire) ===== */
#define CAN_ID_HEARTBEAT_OBC_A  0x100  /* battement de coeur d'OBC-A   */
#define CAN_ID_HEARTBEAT_OBC_B  0x101  /* battement de coeur d'OBC-B   */
#define CAN_ID_TM_REQUEST       0x200  /* demande de telemetrie        */
#define CAN_ID_EPS_TELEMETRY    0x201  /* telemetrie de l'EPS          */
#define CAN_ID_COMMAND          0x300  /* telecommande vers l'EPS      */

/* ===== Temporisations (millisecondes) ===== */
#define HEARTBEAT_PERIOD_MS     100    /* envoi d'un heartbeat         */
#define HEARTBEAT_TIMEOUT_MS    500    /* silence = panne declaree     */
#define TM_REQUEST_PERIOD_MS    1000   /* demande de telemetrie        */

/* ===== Role d'un OBC ===== */
typedef enum {
    OBC_ROLE_STANDBY = 0,   /* secours : surveille, ne commande pas */
    OBC_ROLE_ACTIVE  = 1    /* actif : pilote le satellite          */
} obc_role_t;

/* ===== Heartbeat : 2 octets =====
 * octet 0 : role (obc_role_t)
 * octet 1 : compteur 0..255, augmente a chaque envoi
 */
typedef struct {
    uint8_t role;
    uint8_t counter;
} heartbeat_payload_t;

/* ===== Telemetrie EPS : 6 octets, little-endian ===== */
typedef struct {
    uint16_t voltage_mv;    /* tension batterie, en millivolts      */
    uint16_t current_ma;    /* courant consomme, en milliamperes    */
    int16_t  temp_cdeg;     /* temperature, en centiemes de degre C */
} eps_telemetry_t;

/* ===== Codes de telecommande : octet 0 de la trame 0x300 ===== */
typedef enum {
    CMD_LOAD_OFF = 0x01,    /* couper la charge     */
    CMD_LOAD_ON  = 0x02     /* alimenter la charge  */
} command_code_t;

#endif /* PROTOCOL_H */