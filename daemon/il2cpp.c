// daemon/il2cpp.c — phân giải IL2CPP theo dump thật của Free Fire VN (v4)
#include "il2cpp.h"
#include "mem.h"
#include "cfg.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* offset có thể ghi đè trong offsets.conf (giữ mặc định = giá trị từ dump) */
static uint64_t O_CLASS_SLOT   = 0xBB4D150;  /* slot metadata class GameFacade   */
static uint64_t O_STATIC_FIELDS= 0xB8;       /* Il2CppClass.static_fields        */
static uint64_t O_KLASS_NAME   = 0x10;       /* Il2CppClass.name (const char*)   */
static uint64_t O_GF_MATCHGAME = 0x8;        /* GameFacade.CurrentMatchGame      */
static uint64_t O_GF_LOCAL_UID = 0x58;       /* GameFacade.LocalPlayerUserID     */
static uint64_t O_OBJ_KLASS    = 0x0;        /* Il2CppObject.klass               */
static uint64_t O_STR_LEN      = 0x10;       /* System.String.length (int32)     */
static uint64_t O_STR_CHARS    = 0x14;       /* System.String.chars  (utf16)     */

static uint64_t s_module_base = 0;
static uint64_t s_module_end  = 0;
static uint64_t s_slot_va     = 0;
static uint64_t s_klass       = 0;
static uint64_t s_static      = 0;
static int      s_cfg_loaded  = 0;

static void load_cfg_once(void)
{
    if (s_cfg_loaded) return;
    s_cfg_loaded = 1;
    O_CLASS_SLOT    = cfg_u64("gamefacade_class_slot",    O_CLASS_SLOT);
    O_STATIC_FIELDS = cfg_u64("il2cppclass_static_fields", O_STATIC_FIELDS);
    O_KLASS_NAME    = cfg_u64("il2cppclass_name",          O_KLASS_NAME);
    O_GF_MATCHGAME  = cfg_u64("gf_current_matchgame",      O_GF_MATCHGAME);
    O_GF_LOCAL_UID  = cfg_u64("gf_local_userid",           O_GF_LOCAL_UID);
    O_OBJ_KLASS     = cfg_u64("obj_klass",                 O_OBJ_KLASS);
    O_STR_LEN       = cfg_u64("string_length",             O_STR_LEN);
    O_STR_CHARS     = cfg_u64("string_chars",              O_STR_CHARS);
}

void il_set_module(uint64_t base, uint64_t end)
{
    s_module_base = base;
    s_module_end  = end;
}

int il_attach(int pid)
{
    (void)pid;   /* pmap do mem_attach() của daemon quản lý */
    return 0;
}

/* Đọc chuỗi C trong bộ nhớ game (an toàn: dừng ở NUL, giới hạn maxlen) */
static int read_cstr(uint64_t va, char *out, int maxlen)
{
    if (!va || maxlen <= 1) return -1;
    int n = 0;
    while (n < maxlen - 1) {
        uint64_t chunk = va + n;
        char buf[32];
        int want = 16;
        if (maxlen - 1 - n < want) want = maxlen - 1 - n;
        if (mem_peek(chunk, buf, want) != want) break;
        for (int i = 0; i < want; i++) {
            if (buf[i] == 0) { out[n] = 0; return 0; }
            out[n++] = buf[i];
        }
    }
    out[n] = 0;
    return 0;
}

int il_init(void)
{
    load_cfg_once();
    s_klass = s_static = 0;

    if (!s_module_base) return -1;
    s_slot_va = s_module_base + O_CLASS_SLOT;
    s_klass   = mem_read_ptr(s_slot_va);
    if (!s_klass || (s_klass >> 48) != 0) { s_klass = 0; return -2; }

    /* kiểm lại: klass->name phải là "GameFacade" -> tránh đọc bừa khi chưa init */
    char nm[64] = {0};
    uint64_t namep = mem_read_ptr(s_klass + O_KLASS_NAME);
    if (namep) read_cstr(namep, nm, sizeof(nm));
    if (nm[0] && strcmp(nm, "GameFacade") != 0) {
        printf("[il2cpp] canh bao: class tai slot khong ten GameFacade (%s)\n", nm);
    }

    s_static = mem_read_ptr(s_klass + O_STATIC_FIELDS);
    if (!s_static || (s_static >> 48) != 0) { s_static = 0; return -3; }
    return 0;
}

uint64_t il_class_slot(void)    { return s_slot_va; }
uint64_t il_class_ptr(void)     { return s_klass; }
uint64_t il_static_fields(void) { return s_static; }

uint64_t il_current_matchgame(void)
{
    if (!s_static) return 0;
    uint64_t g = mem_read_ptr(s_static + O_GF_MATCHGAME);
    if (!g || (g >> 48) != 0) return 0;
    return g;
}

uint64_t il_local_userid(void)
{
    if (!s_static) return 0;
    return mem_read_ptr(s_static + O_GF_LOCAL_UID);
}

int il_object_class_name(uint64_t obj, char *out, int outsz)
{
    if (!obj || !out || outsz < 2) return -1;
    uint64_t klass = mem_read_ptr(obj + O_OBJ_KLASS);
    if (!klass || (klass >> 48) != 0) return -2;
    uint64_t namep = mem_read_ptr(klass + O_KLASS_NAME);
    if (!namep) return -3;
    return read_cstr(namep, out, outsz);
}

/* System.String -> UTF-8 thô (byte thấp của UTF-16). Đủ cho tên người chơi. */
int il_read_string(uint64_t str_obj, char *out, int outsz)
{
    if (!str_obj || !out || outsz < 2) return -1;
    int32_t len = mem_read_i32(str_obj + O_STR_LEN);
    if (len <= 0 || len > 512) { out[0] = 0; return -1; }
    int n = 0;
    uint64_t chars = str_obj + O_STR_CHARS;
    for (int i = 0; i < len && n < outsz - 1; i++) {
        uint16_t c = 0;
        if (mem_peek(chars + (uint64_t)i * 2, &c, 2) != 2) break;
        if (c < 0x80) {
            if (c < 0x20) c = ' ';
            out[n++] = (char)c;
        } else {
            /* ký tự ngoài ASCII: thay bằng '?' để khỏi vỡ khung vẽ */
            out[n++] = '?';
        }
    }
    out[n] = 0;
    return 0;
}
