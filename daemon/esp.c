// daemon/esp.c — (v4) đọc entity qua chuỗi IL2CPP thật của Free Fire VN
//
// Chuỗi (đã kiểm bằng disassemble chính UnityFramework của bản FF đang chơi):
//
//   UnityFramework + 0xBB4D150   -> Il2CppClass* (GameFacade)
//   klass + 0xB8                 -> static_fields
//   static_fields + 0x8          -> CurrentMatchGame (MatchGame*)
//   matchgame + 0xC0             -> Dictionary<uint, ReplicationEntity>
//   dict + 0x18 entries / +0x20 count, entry stride 0x18, value ở +0x10
//   value -> object; lọc klass->name == "Player"
//   player + 0x3F8 UserID | 0x434 TeamModeID | 0x498 OriginalNickName | 0x7C IsDead
//
// Toạ độ + máu chưa có sẵn trong dump (Unity giữ vị trí ở native Transform,
// FF không cache ra field managed) -> daemon có chế độ probe để lấy 1 lần trên máy.
// Xem docs/OFFSETS-V4.md.
#include "esp.h"
#include "mem.h"
#include "cfg.h"
#include "scan.h"
#include "il2cpp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { float x, y, z; } vec3_t;

/* ---- offset, mặc định = kết quả dump ---- */
static uint64_t O_MATCH_REP_DICT = 0xC0;
static uint64_t O_DICT_ENTRIES   = 0x18;
static uint64_t O_DICT_COUNT     = 0x20;
static uint64_t O_ENTRY_STRIDE   = 0x18;
static uint64_t O_ENTRY_VALUE    = 0x10;
static uint64_t O_ARRAY_DATA     = 0x20;

static uint64_t O_PL_USERID      = 0x3F8;
static uint64_t O_PL_TEAM        = 0x434;
static uint64_t O_PL_NAME        = 0x498;
static uint64_t O_PL_DEAD        = 0x7C;
static uint64_t O_PL_HP          = 0x0;   /* probe rồi điền ent_hp  */
static uint64_t O_PL_POS         = 0x0;   /* probe rồi điền ent_pos */

static uint64_t s_module_base = 0;
static uint64_t s_module_end  = 0;
static uint64_t s_matrix_va   = 0;
static int      s_transpose   = 0;
static int      s_loaded      = 0;
static int      s_probed      = 0;

static uint64_t s_player_klass = 0;
static char     s_player_cls_name[32] = "Player";

static int s_matrix_fail = 0;

void esp_reset(void)
{
    /* giữ lại matrix + module base: quét __DATA tốn thời gian, chỉ quét lại
       khi matrix đọc ra rác (xem esp_update) */
    s_player_klass = 0;
    s_matrix_fail = 0;
}

static void load_cfg(void)
{
    if (s_loaded) return;
    s_loaded = 1;
    O_MATCH_REP_DICT = cfg_u64("matchgame_rep_dict", O_MATCH_REP_DICT);
    O_DICT_ENTRIES   = cfg_u64("dict_entries",       O_DICT_ENTRIES);
    O_DICT_COUNT     = cfg_u64("dict_count",         O_DICT_COUNT);
    O_ENTRY_STRIDE   = cfg_u64("dict_entry_stride",  O_ENTRY_STRIDE);
    O_ENTRY_VALUE    = cfg_u64("dict_entry_value",   O_ENTRY_VALUE);
    O_ARRAY_DATA     = cfg_u64("array_data",         O_ARRAY_DATA);
    O_PL_USERID      = cfg_u64("player_userid",      O_PL_USERID);
    O_PL_TEAM        = cfg_u64("player_team",        O_PL_TEAM);
    O_PL_NAME        = cfg_u64("player_name",        O_PL_NAME);
    O_PL_DEAD        = cfg_u64("player_dead",        O_PL_DEAD);
    O_PL_HP          = cfg_u64("ent_hp",             0);
    O_PL_POS         = cfg_u64("ent_pos",            0);
    s_transpose      = (int)cfg_u64("w2s_transpose", 1);

    const char *pn = cfg_str("player_class_name", "Player");
    if (pn && *pn) {
        strncpy(s_player_cls_name, pn, sizeof(s_player_cls_name) - 1);
        s_player_cls_name[sizeof(s_player_cls_name) - 1] = 0;
    }
}

/* ==================  world -> screen  ================== */

int esp_w2s(const float *vp, float x, float y, float z,
            float sw, float sh, float *ox, float *oy)
{
    float cx, cy, cw;
    if (!s_transpose) {
        /* Matrix4x4 của Unity lưu column-major: hàng 0 = vp[0],vp[4],vp[8],vp[12] */
        cx = vp[0]*x + vp[4]*y + vp[8]*z  + vp[12];
        cy = vp[1]*x + vp[5]*y + vp[9]*z  + vp[13];
        cw = vp[3]*x + vp[7]*y + vp[11]*z + vp[15];
    } else {
        cx = vp[0]*x + vp[1]*y + vp[2]*z  + vp[3];
        cy = vp[4]*x + vp[5]*y + vp[6]*z  + vp[7];
        cw = vp[12]*x + vp[13]*y + vp[14]*z + vp[15];
    }
    if (cw < 0.001f) return 0;
    float ndc_x = cx / cw;
    float ndc_y = cy / cw;
    if (ndc_x < -1.6f || ndc_x > 1.6f || ndc_y < -1.6f || ndc_y > 1.6f) return 0;
    *ox = (ndc_x * 0.5f + 0.5f) * sw;
    *oy = (1.0f - (ndc_y * 0.5f + 0.5f)) * sh;
    return 1;
}

/* ==================  camera matrix  ================== */

/* Ma trận view-projection 4x4. Unity lưu Matrix4x4 theo column-major
   (hàng 0 = m[0],m[4],m[8],m[12]), nhưng vài bản build copy ra buffer theo
   row-major -> thử cả 2 chiều, chọn chiều nào thoả điều kiện.

   Điều kiện của một VP (P*V):
     - hàng 3 (w) = hàng z của view = vector đơn vị  -> |w.xyz| ~ 1
     - hàng 3.w = -dot(forward, eye)  -> khác 0 khi camera không ở gốc toạ độ
     - |hàng 0| = 1/(aspect*tan(fov/2)), |hàng 1| = 1/tan(fov/2)
       -> tỉ lệ |hàng 0| / |hàng 1| = 1/aspect (0.3 .. 1.3)                */
static void vp_row(const float *m, int transpose, int row, float out[4])
{
    for (int c = 0; c < 4; c++)
        out[c] = transpose ? m[c * 4 + row] : m[row * 4 + c];
}

static int vp_score_mode(const float *m, int transpose)
{
    for (int i = 0; i < 16; i++) if (!isfinite(m[i])) return -1;

    float r0[4], r1[4], r3[4];
    vp_row(m, transpose, 0, r0);
    vp_row(m, transpose, 1, r1);
    vp_row(m, transpose, 3, r3);

    float wl = sqrtf(r3[0]*r3[0] + r3[1]*r3[1] + r3[2]*r3[2]);
    if (wl < 0.97f || wl > 1.03f) return -1;
    if (fabsf(r3[3]) < 0.5f) return -1;              /* camera ở gốc toạ độ? bỏ */

    float l0 = sqrtf(r0[0]*r0[0] + r0[1]*r0[1] + r0[2]*r0[2]);
    float l1 = sqrtf(r1[0]*r1[0] + r1[1]*r1[1] + r1[2]*r1[2]);
    if (l0 < 0.3f || l0 > 6.0f) return -1;
    if (l1 < 0.3f || l1 > 6.0f) return -1;
    float ar = l0 / l1;
    if (ar < 0.3f || ar > 1.3f) return -1;

    int score = 0;
    if (fabsf(r0[3]) > 1.0f || fabsf(r1[3]) > 1.0f) score += 2;   /* có tịnh tiến */
    if (fabsf(r3[3]) > 10.0f) score += 1;
    if (l1 > 0.8f && l1 < 3.0f) score += 1;                       /* fov 40..90 */
    return score;
}

/* trả về điểm cao nhất; mode thắng ghi vào *out_mode (0 = column-major) */
static int vp_score(const float *m, int *out_mode)
{
    int a = vp_score_mode(m, 0);
    int b = vp_score_mode(m, 1);
    if (a < 0 && b < 0) return -1;
    if (a >= b) { if (out_mode) *out_mode = 0; return a; }
    if (out_mode) *out_mode = 1;
    return b;
}

static int scan_matrix_in_range(uint64_t start, uint64_t size, uint64_t *out, int max_out)
{
    const size_t chunk = 1 << 20;
    const size_t win = 64 + 16;
    uint8_t *buf = malloc(chunk + win);
    if (!buf) return 0;

    int found = 0;
    uint64_t va = start, end = start + size;
    size_t carry = 0;

    while (va < end && found < max_out) {
        size_t want = chunk;
        if (va + want > end) want = (size_t)(end - va);
        if (mem_read(mem_pmap(), va, buf + carry, want) <= 0) { va += want; carry = 0; continue; }
        size_t total = carry + want;

        for (size_t i = 0; i + 64 <= total && found < max_out; i += 4) {
            float m[16];
            memcpy(m, buf + i, sizeof(m));
            if (vp_score(m, NULL) >= 0) {
                uint64_t hit = va - carry + i;
                int dup = 0;
                for (int k = 0; k < found; k++)
                    if (out[k] + 0x200 > hit && hit + 0x200 > out[k]) { dup = 1; break; }
                if (!dup) out[found++] = hit;
            }
        }
        if (total >= win) { memmove(buf, buf + total - win, win); carry = win; }
        else carry = total;
        va += want;
    }
    free(buf);
    return found;
}

static uint64_t scan_matrix_auto(void)
{
    if (!s_module_base) return 0;

    uint8_t hdr[0x4000];
    memset(hdr, 0, sizeof(hdr));
    if (mem_peek(s_module_base, hdr, sizeof(hdr)) <= 0) return 0;

    uint32_t magic, ncmds, sizeofcmds;
    memcpy(&magic, hdr, 4);
    memcpy(&ncmds, hdr + 16, 4);
    memcpy(&sizeofcmds, hdr + 20, 4);
    if (magic != 0xfeedfacf || ncmds == 0 || ncmds > 4096 ||
        sizeofcmds > sizeof(hdr) - 32) return 0;

    uint64_t cands[16];
    int ncand = 0;
    uint32_t off = 32;
    for (uint32_t i = 0; i < ncmds && off + 72 <= 32 + sizeofcmds; i++) {
        uint32_t cmd, cmdsize;
        memcpy(&cmd, hdr + off, 4);
        memcpy(&cmdsize, hdr + off + 4, 4);
        if (cmdsize < 8) break;
        if (cmd == 0x19) {
            char seg[17];
            memcpy(seg, hdr + off + 8, 16);
            seg[16] = 0;
            if (!strncmp(seg, "__DATA", 6)) {
                uint64_t vmaddr, vmsize;
                memcpy(&vmaddr, hdr + off + 24, 8);
                memcpy(&vmsize, hdr + off + 32, 8);
                if (vmsize > 0 && vmsize < (1ULL << 30))
                    ncand += scan_matrix_in_range(s_module_base + vmaddr, vmsize,
                                                  cands + ncand, 16 - ncand);
            }
        }
        off += cmdsize;
    }

    uint64_t best = 0;
    int best_score = -1, best_mode = 0;
    for (int i = 0; i < ncand; i++) {
        float m[16];
        if (mem_peek(cands[i], m, sizeof(m)) != (int)sizeof(m)) continue;
        int mode = 0;
        int sc = vp_score(m, &mode);
        if (sc > best_score) { best_score = sc; best = cands[i]; best_mode = mode; }
    }

    if (best) {
        /* best_mode == 1 -> bộ nhớ là column-major (đúng kiểu Unity)
           -> esp_w2s dùng nhánh transpose = 0 */
        s_transpose = best_mode ? 0 : 1;
        printf("[esp] matrix auto: VA=0x%llx  matrix_off=0x%llx  score=%d layout=%s\n",
               (unsigned long long)best,
               (unsigned long long)(best - s_module_base), best_score,
               best_mode ? "column-major (w2s_transpose=0)" : "row-major (w2s_transpose=1)");
        printf("[esp] cap nhat offsets.conf: matrix_off = 0x%llx\n",
               (unsigned long long)(best - s_module_base));
    } else {
        printf("[esp] matrix auto: khong tim thay -> dung matrix_off / matrix_sig\n");
    }
    return best;
}

static void read_view_matrix(float out[16])
{
    mem_peek(s_matrix_va, out, 16 * sizeof(float));
    int nonzero = 0;
    for (int i = 0; i < 16; i++) {
        if (isfinite(out[i]) && fabsf(out[i]) > 1e-6f) nonzero++;
        else if (!isfinite(out[i])) out[i] = 0.0f;
    }
    if (nonzero < 8) memset(out, 0, 16 * sizeof(float));
}

/* ==================  resolve  ================== */

int esp_resolve(int pid)
{
    load_cfg();
    if (mem_attach(pid) != 0) return -1;

    if (!s_module_base) {
        const char *mod = cfg_str("unity_module", "UnityFramework");
        if (mem_find_module(mod, &s_module_base, &s_module_end) != 0) {
            s_module_base = mem_base();
            s_module_end  = s_module_base ? s_module_base + 0x2000000ULL : 0;
        }
        printf("[esp] module %s: 0x%llx .. 0x%llx\n", mod,
               (unsigned long long)s_module_base, (unsigned long long)s_module_end);
    }
    if (!s_module_base) return -2;

    il_set_module(s_module_base, s_module_end);
    int rc = il_init();
    if (rc != 0) {
        printf("[esp] il2cpp loi %d — GameFacade chua init (con o lobby?)\n", rc);
        return -3;
    }
    printf("[esp] GameFacade klass=0x%llx static=0x%llx matchgame=0x%llx uid=%llu\n",
           (unsigned long long)il_class_ptr(),
           (unsigned long long)il_static_fields(),
           (unsigned long long)il_current_matchgame(),
           (unsigned long long)il_local_userid());

    uint64_t moff = cfg_u64("matrix_off", 0);
    if (moff) {
        s_matrix_va = s_module_base + moff;
    } else {
        const char *sig = cfg_str("matrix_sig", "");
        if (sig && *sig) {
            uint64_t hits[8] = {0};
            if (scan_aob(0, s_module_base, s_module_end - s_module_base, sig, hits, 8) > 0)
                s_matrix_va = hits[0];
        }
        if (!s_matrix_va && cfg_i64("matrix_auto", 1))
            s_matrix_va = scan_matrix_auto();
    }
    if (!s_matrix_va) return -4;
    return 0;
}

/* ==================  player  ================== */

static int is_player_obj(uint64_t obj)
{
    uint64_t klass = mem_read_ptr(obj);
    if (!klass || (klass >> 48) != 0) return 0;
    if (s_player_klass) return klass == s_player_klass;

    char nm[40] = {0};
    if (il_object_class_name(obj, nm, sizeof(nm)) != 0) return 0;
    if (strcmp(nm, s_player_cls_name) != 0) return 0;
    s_player_klass = klass;
    printf("[esp] Player klass = 0x%llx\n", (unsigned long long)klass);
    return 1;
}

/* đọc Vector3 ở offset, có thể đi qua chuỗi con trỏ ent_pos_chain_0..3 */
static int read_vec3_off(uint64_t obj, uint64_t off, vec3_t *out)
{
    if (!off) return 0;
    uint64_t p = obj;
    for (int i = 0; i < 4; i++) {
        char k[32];
        snprintf(k, sizeof(k), "ent_pos_chain_%d", i);
        uint64_t hop = cfg_u64(k, 0);
        if (!hop) break;
        p = mem_read_ptr(p + hop);
        if (!p || (p >> 48) != 0) return 0;
    }
    vec3_t v;
    if (mem_peek(p + off, &v, sizeof(v)) != (int)sizeof(v)) return 0;
    if (!isfinite(v.x) || !isfinite(v.y) || !isfinite(v.z)) return 0;
    if (fabsf(v.x) > 100000.0f || fabsf(v.z) > 100000.0f ||
        v.y < -2000.0f || v.y > 5000.0f) return 0;
    if (v.x == 0.0f && v.y == 0.0f && v.z == 0.0f) return 0;
    *out = v;
    return 1;
}

static int32_t read_hp(uint64_t obj)
{
    if (!O_PL_HP) return 0;
    int type = (int)cfg_i64("hp_type", 1);   /* 0=int32 1=uint16 2=float */
    int32_t hp = 0;
    if (type == 1) {
        uint16_t v = 0;
        if (mem_peek(obj + O_PL_HP, &v, 2) == 2) hp = v;
    } else if (type == 2) {
        float f = mem_read_f32(obj + O_PL_HP);
        if (isfinite(f)) hp = (int32_t)f;
    } else {
        hp = mem_read_i32(obj + O_PL_HP);
    }
    int maxv = (int)cfg_i64("hp_max", 100);
    if (maxv > 0 && hp > maxv) hp = maxv;
    if (hp < 0) hp = 0;
    return hp;
}

/* ==================  probe  ================== */
/* In ra log các ứng viên để điền ent_pos / ent_hp. Bật: probe = 1 */
static void probe_player(uint64_t obj, uint64_t uid, uint32_t team, const char *name)
{
    printf("[probe] ---- player uid=%llu team=%u name=%s obj=0x%llx ----\n",
           (unsigned long long)uid, team, name && name[0] ? name : "?",
           (unsigned long long)obj);

    const char *vl = cfg_str("probe_vec", "");
    if (vl && *vl) {
        char tmp[256];
        strncpy(tmp, vl, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = 0;
        char *save = NULL;
        for (char *tok = strtok_r(tmp, ", ", &save); tok; tok = strtok_r(NULL, ", ", &save)) {
            uint64_t off = strtoull(tok, NULL, 0);
            vec3_t v = {0, 0, 0};
            mem_peek(obj + off, &v, sizeof(v));
            printf("[probe]   vec @0x%llx = (%.2f, %.2f, %.2f)\n",
                   (unsigned long long)off, v.x, v.y, v.z);
        }
    }

    const char *hl = cfg_str("probe_hp", "");
    if (hl && *hl) {
        char tmp[256];
        strncpy(tmp, hl, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = 0;
        char *save = NULL;
        for (char *tok = strtok_r(tmp, ", ", &save); tok; tok = strtok_r(NULL, ", ", &save)) {
            uint64_t off = strtoull(tok, NULL, 0);
            uint16_t u16 = 0; int32_t i32 = mem_read_i32(obj + off); float f = 0;
            mem_peek(obj + off, &u16, 2);
            mem_peek(obj + off, &f, 4);
            printf("[probe]   @0x%llx u16=%u i32=%d f=%.3f\n",
                   (unsigned long long)off, u16, i32, f);
        }
    }

    /* quét cặp u16 (máu hiện tại / máu tối đa) trong vùng object */
    uint64_t hfrom = cfg_u64("probe_hp_from", 0x80);
    uint64_t hto   = cfg_u64("probe_hp_to",   0x800);
    if (hto > hfrom && (hto - hfrom) <= 0x2000) {
        uint8_t raw[0x2000];
        int n = mem_peek(obj + hfrom, raw, (size_t)(hto - hfrom));
        for (int i = 0; i + 4 <= n; i += 2) {
            uint16_t a, b;
            memcpy(&a, raw + i, 2);
            memcpy(&b, raw + i + 2, 2);
            if (a >= 1 && a <= 200 && b >= 1 && b <= 200 && a <= b)
                printf("[probe]   cap u16 @0x%llx: %u / %u\n",
                       (unsigned long long)(hfrom + i), a, b);
        }
    }

    uint64_t tr = mem_read_ptr(obj + cfg_u64("player_transform", 0x58));
    if (tr && (tr >> 48) == 0) {
        uint64_t nat = mem_read_ptr(tr + 0x10);
        printf("[probe]   Transform=0x%llx native=0x%llx\n",
               (unsigned long long)tr, (unsigned long long)nat);
    }
}

/* ==================  update  ================== */

int esp_update(esp_shared_t *sh, float sw, float sh_h)
{
    if (!s_matrix_va) return -1;

    float vp[16];
    read_view_matrix(vp);
    if (vp[0] == 0.0f && vp[5] == 0.0f && vp[10] == 0.0f) {
        if (++s_matrix_fail > 120) { s_matrix_va = 0; s_matrix_fail = 0; }
        return -2;
    }
    s_matrix_fail = 0;

    uint64_t mg = il_current_matchgame();
    if (!mg) return -3;

    uint64_t dict = mem_read_ptr(mg + O_MATCH_REP_DICT);
    if (!dict) return -4;

    uint64_t entries = mem_read_ptr(dict + O_DICT_ENTRIES);
    int32_t  count   = mem_read_i32(dict + O_DICT_COUNT);
    if (!entries || count <= 0) return -5;
    if (count > 4096) count = 4096;

    uint64_t data = entries + O_ARRAY_DATA;

    float maxd    = (float)cfg_i64("max_distance", 800);
    float headY   = (float)cfg_i64("head_offset_mm", 1650) / 1000.0f;
    int   max_ent = (int)cfg_u64("list_max", ESP_MAX_ENT);
    int   probe   = (int)cfg_i64("probe", 0);
    if (max_ent > ESP_MAX_ENT) max_ent = ESP_MAX_ENT;

    uint64_t local_uid = il_local_userid();
    int local_team = -1;
    vec3_t local_pos; int have_local_pos = 0;

    /* pass 1: tìm mình (team + vị trí để tính khoảng cách) */
    for (int i = 0; i < count; i++) {
        uint64_t obj = mem_read_ptr(data + (uint64_t)i * O_ENTRY_STRIDE + O_ENTRY_VALUE);
        if (!obj || (obj >> 48) != 0) continue;
        if (!is_player_obj(obj)) continue;

        if (probe && !s_probed) {
            char nm[24] = {0};
            uint64_t sp = O_PL_NAME ? mem_read_ptr(obj + O_PL_NAME) : 0;
            if (sp) il_read_string(sp, nm, sizeof(nm));
            probe_player(obj, mem_read_ptr(obj + O_PL_USERID),
                         mem_read32(obj + O_PL_TEAM), nm);
            s_probed = 1;
        }
        if (local_uid && mem_read_ptr(obj + O_PL_USERID) == local_uid) {
            local_team = (int)mem_read32(obj + O_PL_TEAM);
            have_local_pos = read_vec3_off(obj, O_PL_POS, &local_pos);
            break;
        }
    }

    int out = 0, players = 0;
    for (int i = 0; i < count && out < max_ent; i++) {
        uint64_t obj = mem_read_ptr(data + (uint64_t)i * O_ENTRY_STRIDE + O_ENTRY_VALUE);
        if (!obj || (obj >> 48) != 0) continue;
        if (!is_player_obj(obj)) continue;
        players++;

        uint64_t uid  = mem_read_ptr(obj + O_PL_USERID);
        uint32_t team = mem_read32(obj + O_PL_TEAM);
        uint8_t  dead = 0;
        mem_peek(obj + O_PL_DEAD, &dead, 1);
        int is_self = (local_uid && uid == local_uid);

        if (cfg_i64("skip_dead", 1) && dead) continue;
        if (cfg_i64("skip_self", 1) && is_self) continue;
        if (cfg_i64("team_mode", 0) == 1 && local_team >= 0 && (int)team == local_team) continue;

        vec3_t pos;
        if (!read_vec3_off(obj, O_PL_POS, &pos)) continue;
        if (maxd > 0.0f && have_local_pos) {
            float dx = pos.x - local_pos.x, dy = pos.y - local_pos.y, dz = pos.z - local_pos.z;
            if (sqrtf(dx*dx + dy*dy + dz*dz) > maxd) continue;
        }

        float hx, hy, fx, fy;
        if (!esp_w2s(vp, pos.x, pos.y + headY, pos.z, sw, sh_h, &hx, &hy)) continue;
        if (!esp_w2s(vp, pos.x, pos.y,          pos.z, sw, sh_h, &fx, &fy)) continue;

        float h = fy - hy;
        if (h < 4.0f || h > sh_h) continue;
        float w = h * 0.52f;

        esp_ent_t *t = &sh->ent[out++];
        t->visible  = 1;
        if (have_local_pos) {
            float dx = pos.x - local_pos.x, dy = pos.y - local_pos.y, dz = pos.z - local_pos.z;
            t->distance = (int32_t)sqrtf(dx*dx + dy*dy + dz*dz);
        } else {
            t->distance = -1;
        }
        t->hp    = read_hp(obj);
        t->team  = (int32_t)team;
        t->self  = is_self ? 1 : 0;
        t->head[0] = hx; t->head[1] = hy;
        t->feet[0] = fx; t->feet[1] = fy;
        t->box[0] = fx - w * 0.5f;
        t->box[1] = hy;
        t->box[2] = fx + w * 0.5f;
        t->box[3] = fy;
        if (O_PL_NAME) {
            uint64_t sp = mem_read_ptr(obj + O_PL_NAME);
            if (sp) il_read_string(sp, t->name, sizeof(t->name));
        }
    }

    // cả trận không có Player nào (đang ở lobby / chưa vào trận)
    if (!players && !s_probed && probe)
        printf("[esp] %d entity trong dict, chua co Player (vao tran roi thu lai)\n", count);

    return out;
}
