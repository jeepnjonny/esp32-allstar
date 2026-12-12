// SPDX-License-Identifier: GPL-3.0-or-later
// Editable DTMF command table: each entry maps a code (like "*3") to an
// action. Actions that take a node number read the digits after the code.
// The default table follows the AllStarLink (app_rpt) rpt.conf layout, so the
// same codes do the same things as on an ASL node. Portable C, host-tested.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define CFG_MAX_CMDS 64

// The comment after each action names the app_rpt function it matches.
// New actions go at the end: the stored table saves action names, not
// numbers, but the host tests and the UI list them in this order.
typedef enum {
    ACT_NONE = 0,
    ACT_DISCONNECT,      // <node>  ilink,1 (not a permanent link: that takes ilink,11)
    ACT_MONITOR,         // <node>  ilink,2
    ACT_CONNECT,         // <node>  ilink,3
    ACT_CONNECT_PERM,    // <node>  ilink,13
    ACT_STATUS,          //         ilink,5 (and status,13)
    ACT_DISCONNECT_ALL,  //         ilink,6
    ACT_ID,              //         status,1 / status,11
    ACT_SAY_IP,          //         (this node only)
    ACT_PANEL_OFF,       //         (this node only)
    ACT_PANEL_ON,
    ACT_MIC_OFF,
    ACT_MIC_ON,
    ACT_LAST_KEYED,          //         ilink,7
    ACT_LOCAL_MONITOR,       // <node>  ilink,8
    ACT_DISCONNECT_PERM,     // <node>  ilink,11
    ACT_MONITOR_PERM,        // <node>  ilink,12
    ACT_FULL_STATUS,         //         ilink,15 (and status,14)
    ACT_RECONNECT,           //         ilink,16
    ACT_LOCAL_MONITOR_PERM,  // <node> ilink,18
    ACT_TIME,                //         status,2 / status,12
    ACT_VERSION,             //         status,3
    ACT_LAST_USER,           //         status,5
    ACT_SYS_ENABLE,          //         cop,2
    ACT_SYS_DISABLE,         //         cop,3
    ACT_TOT_ENABLE,          //         cop,7
    ACT_TOT_DISABLE,         //         cop,8
    ACT_LINK_ENABLE,         //         cop,11
    ACT_LINK_DISABLE,        //         cop,12
    ACT_USER_ENABLE,         //         cop,17
    ACT_USER_DISABLE,        //         cop,18
    ACT_ALT_HANG_ON,         //         cop,19
    ACT_ALT_HANG_OFF,        //         cop,20
    ACT_TELEM_ON,            //         cop,33
    ACT_TELEM_OFF,           //         cop,34
    ACT_TELEM_TIMED,         //         cop,35
    ACT_LAT_ENABLE,          //         cop,45
    ACT_LAT_DISABLE,         //         cop,46
    ACT_INCOMING_OFF,        //         cop,49
    ACT_INCOMING_ON,         //         cop,50
    ACT_LOGIN,               // <id+code> auth,a
    ACT_LOGIN_STATUS,        //         auth,s
    ACT_LOGOUT,              //         auth,l
    // radio control through the RS232 port (app_rpt remote base functions)
    ACT_CAT_MEM,        // <ch>    remote,1
    ACT_CAT_FREQ,       // MMM*kkk*o remote,2
    ACT_CAT_TX_TONE,    // ttt*t   remote,3
    ACT_CAT_RX_TONE,    // ttt*t   remote,4
    ACT_CAT_STATUS,     //         remote,5
    ACT_CAT_MODE,       // <m>     remote,6
    ACT_CAT_RX_PL_OFF,  //         remote,100
    ACT_CAT_RX_PL_ON,   //         remote,101
    ACT_CAT_TX_PL_OFF,  //         remote,102
    ACT_CAT_TX_PL_ON,   //         remote,103
    ACT_CAT_PWR_LOW,    //         remote,104
    ACT_CAT_PWR_MED,    //         remote,105
    ACT_CAT_PWR_HIGH,   //         remote,106
    // scheduler switches (appended: stored tables name actions, not numbers, but keep the order)
    ACT_SCHED_ENABLE,   //         cop,15
    ACT_SCHED_DISABLE,  //         cop,16
    ACT_COUNT
} cmd_action_t;

// Which group of control-operator switches gates an action (app_rpt:
// linking functions need linkfundisable off, status needs userfundisable off).
typedef enum { CMDK_OTHER, CMDK_LINK, CMDK_USER } cmd_kind_t;

// login: this command needs a DTMF login (*A1) first, when DTMF logins are set up
typedef struct {
    char code[8];
    uint8_t action;
    bool login;
} cfg_cmd_t;

typedef struct {
    const char *name;
    const char *label;
    bool takes_node;
    uint8_t kind;
} cmd_action_info_t;
extern const cmd_action_info_t CMD_ACTIONS[ACT_COUNT];

int cmd_action_by_name(const char *name);  // ACT_NONE if unknown
// What follows the code, for help text: "<node>", "MMM*kkk*o", ... ("" for none)
const char *cmd_action_arg(int act);
// How many '*' an action's digits may hold (frequency 2, tone 1, else 0).
int cmd_action_stars(int act);
// For the DTMF collector: partial is a command being keyed ("*61146") and
// the next digit is '*'. True when it belongs to the command (the frequency
// and tone arguments), false when it starts a new one.
bool cmd_star_continues(const cfg_cmd_t *t, const char *partial);
// Split a macro's text into its commands, the way the DTMF collector would
// hear them: "*32000*81" and "*32000 *81" are both two commands. A '*' starts
// a new command unless it belongs to a frequency or tone argument; spaces
// also end a command. Returns the count, or -1 when there are more than max
// commands or one is 31 characters or longer. Pieces are not checked
// against the table.
int cmd_split_macro(const cfg_cmd_t *t, const char *s, char out[][32], int max);
void cmd_table_defaults(cfg_cmd_t *t);
// The table older firmware shipped as its default. A stored table equal to
// it was never edited, so it is moved to the ASL layout.
bool cmd_table_is_old_default(const cfg_cmd_t *t);
// Find the entry for a full command string such as "*32000". Node actions
// need at least one digit after the code; others need an exact match. The
// longest matching code wins. Returns the entry's index and sets *arg to the
// digits after the code ("" for none), or -1.
int cmd_find(const cfg_cmd_t *t, const char *cmd, const char **arg);
// The same, returning the action (ACT_NONE for no match).
int cmd_match(const cfg_cmd_t *t, const char *cmd, const char **arg);
// Check a table: codes start with '*', are 2-7 DTMF digits, are unique,
// and actions are valid. Fills err on failure.
bool cmd_table_valid(const cfg_cmd_t *t, char *err, int errlen);
