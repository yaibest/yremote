#include "ui/strings.h"
#include "os/wake.h"

#include <string.h>

static const char *const en[STR_COUNT] = {
    [STR_APP] = "YRemote",
    [STR_THIS_COMPUTER] = "This computer",
    [STR_HOSTING] = "Others can connect",
    [STR_HOSTING_OFF] = "Not taking connections",
    [STR_ADDRESS] = "Address",
    [STR_KEY] = "Key",
    [STR_NUMBER] = "Number",
    [STR_CODE] = "Code",
    [STR_VIEWERS] = "Connected to this computer",
    [STR_NO_VIEWERS] = "Nobody",
    [STR_DISCONNECT] = "Disconnect",
    [STR_CONNECTED] = "Connected",
    [STR_NONE_CONNECTED] = "No connections yet",
    [STR_CONNECT_TO] = "Connect to a computer",
    [STR_HOST_FIELD] = "Address:port or number",
    [STR_KEY_FIELD] = "Key or code",
    [STR_CONNECT] = "Connect",
    [STR_EMPTY_TITLE] = "Control another computer",
    [STR_EMPTY_BODY] = "Type its address or number and its key on the left.",
    [STR_CONNECTING] = "Connecting…",
    [STR_ASKING] = "Waiting for the other side to allow it…",
    [STR_REFUSED] = "Refused",
    [STR_CLOSED] = "Ended",
    [STR_RECONNECTING] = "Reconnecting…",
    [STR_ASK_TITLE] = "Someone wants to see this computer",
    [STR_ASK_BODY] = "%s asks to connect. Allow it?",
    [STR_ALLOW] = "Allow viewing",
    [STR_ALLOW_CONTROL] = "Allow control",
    [STR_REFUSE] = "Refuse",
    [STR_BEING_VIEWED] = "%d connected to this computer",
    [STR_PATH_P2P] = "Direct",
    [STR_PATH_RELAY] = "Relay",
    [STR_PATH_WS] = "Relay (WebSocket)",
    [STR_PATH_NONE] = "—",
    [STR_FIT] = "Fit",
    [STR_ACTUAL] = "1:1",
    [STR_NO_SCREEN_PERMISSION] = "Allow Screen Recording for YRemote in System Settings",
    [STR_SIDEBAR] = "Sidebar",
    [STR_ACCESS_PW] = "Access password (unattended)",
    [STR_SET] = "Set",
    [STR_CLEAR] = "Clear",
    [STR_PW_SHORT] = "At least 8 characters",
    [STR_PW_ON] = "Connections need the access password; no prompt",
    [STR_PW_FIELD] = "Access password (if it has one)",
    [STR_BY_SERVICE] = "The YRemote service takes connections to this computer (installed: it runs with nobody logged in)",
};

static const char *const zh[STR_COUNT] = {
    [STR_APP] = "YRemote",
    [STR_THIS_COMPUTER] = "本机",
    [STR_HOSTING] = "允许别人连接",
    [STR_HOSTING_OFF] = "不接受连接",
    [STR_ADDRESS] = "地址",
    [STR_KEY] = "密钥",
    [STR_NUMBER] = "编号",
    [STR_CODE] = "临时码",
    [STR_VIEWERS] = "正在连着本机",
    [STR_NO_VIEWERS] = "没有",
    [STR_DISCONNECT] = "断开",
    [STR_CONNECTED] = "已连接",
    [STR_NONE_CONNECTED] = "还没有连接",
    [STR_CONNECT_TO] = "连接到一台电脑",
    [STR_HOST_FIELD] = "地址:端口 或 编号",
    [STR_KEY_FIELD] = "密钥 或 临时码",
    [STR_CONNECT] = "连接",
    [STR_EMPTY_TITLE] = "控制另一台电脑",
    [STR_EMPTY_BODY] = "在左边输入它的地址或编号和密钥。",
    [STR_CONNECTING] = "正在连接…",
    [STR_ASKING] = "等对方允许…",
    [STR_REFUSED] = "对方拒绝了",
    [STR_CLOSED] = "已结束",
    [STR_RECONNECTING] = "重连中…",
    [STR_ASK_TITLE] = "有人想看这台电脑",
    [STR_ASK_BODY] = "%s 请求连接，允许吗？",
    [STR_ALLOW] = "允许查看",
    [STR_ALLOW_CONTROL] = "允许控制",
    [STR_REFUSE] = "拒绝",
    [STR_BEING_VIEWED] = "%d 个连接正在看这台电脑",
    [STR_PATH_P2P] = "直连",
    [STR_PATH_RELAY] = "中转",
    [STR_PATH_WS] = "中转（WebSocket）",
    [STR_PATH_NONE] = "—",
    [STR_FIT] = "适应",
    [STR_ACTUAL] = "1:1",
    [STR_NO_SCREEN_PERMISSION] = "请在系统设置里允许 YRemote 录制屏幕",
    [STR_SIDEBAR] = "侧栏",
    [STR_ACCESS_PW] = "访问密码（无人值守）",
    [STR_SET] = "设置",
    [STR_CLEAR] = "清除",
    [STR_PW_SHORT] = "至少 8 个字符",
    [STR_PW_ON] = "连接要输入访问密码，不再弹确认",
    [STR_PW_FIELD] = "访问密码（对方设了才填）",
    [STR_BY_SERVICE] = "这台电脑由 YRemote 服务接受连接（已安装：没人登录时也能连）",
};

static const char *const *table = en;

void strings_init(void) {
    char loc[32] = "";
    yr_locale(loc, sizeof loc);
    table = !strncmp(loc, "zh", 2) ? zh : en;
}

const char *S(str_id id) {
    if (id < 0 || id >= STR_COUNT) return "";
    return table[id] ? table[id] : en[id] ? en[id] : "";
}
