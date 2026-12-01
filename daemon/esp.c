// daemon/esp.c
#include "esp.h"
#include "mem.h"
#include "cfg.h"
#include "scan.h"
#include "ffkrw.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

typedef struct { float x, y, z; } vec3_t;

static uint64_t s_module_base = 0;
static uint64_t s_module_end  = 0;
static uint64_t s_matrix_va   = 0;
static uint64_t s_list_va     = 0;
static int      s_pid         = 0;
static int      s_transpose   = 0;

void esp_reset(void)
{
    s_module_base = s_module_end = s_matrix_va = s_list_va = 0;
    s_pid = 0;
}

int esp_w2s(const float *vp, float x, float y, float z,
            float sw, float sh, float *ox, float *oy)
{
    float cx, cy, cw;
    if (!s_transpose) {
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

static void read_view_matrix(float out[16])
{
    mem_peek(s_matrix_va, out, 16 * sizeof(float));
    int nonzero = 0;
    for (int i = 0; i < 16; i++) {
        if (isfinite(out[i]) && fabsf(out[i]) > 1e-6f) nonzero++;
        else out[i] = 0.0f;
    }
    if (nonzero < 8) memset(out, 0, 16 * sizeof(float));
}

static int read_entity(uint64_t obj, esp_ent_t *e, float max_dist, vec3_t cam)
{
    uint64_t p = obj;
    for (int i = 0; i < 6; i++) {
        char k[32];
        snprintf(k, sizeof(k), "ent_pos_chain_%d", i);
        uint64_t off = cfg_u64(k, 0);
        if (!off) break;
        p = mem_read_ptr(p + off);
        if (!p) return 0;
    }
    vec3_t pos;
    if (mem_peek(p, &pos, sizeof(pos)) <= 0) return 0;
    if (!isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z)) return 0;

    float dx = pos.x - cam.x, dy = pos.y - cam.y, dz = pos.z - cam.z;
    float d  = sqrtf(dx*dx + dy*dy + dz*dz);
    if (d > max_dist || d < 0.2f) return 0;

    e->distance = (int32_t)d;
    uint64_t hpoff = cfg_u64("ent_hp", 0);
    e->hp = hpoff ? (int32_t)mem_read_i32(obj + hpoff) : 0;
    e->visible = 1;

    uint64_t noff = cfg_u64("ent_name", 0);
    uint64_t nameva = noff ? mem_read_ptr(obj + noff) : 0;
    if (nameva) mem_read_cs(nameva, e->name, sizeof(e->name));
    else        e->name[0] = 0;

    /* tạm giữ world pos */
    e->head[0] = pos.x; e->head[1] = pos.y;
    e->feet[0] = pos.z;
    return 1;
}

int esp_resolve(int pid)
{
    esp_reset();
    if (mem_attach(pid) != 0) return -1;
    s_pid = pid;

    uint64_t task = mem_task_of(mem_proc_by_pid(pid));
    uint64_t map  = ffkrw_read64(task + cfg_u64("task_map", 0x0));

    const char *mod = cfg_str("unity_module", "UnityFramework");
    if (scan_find_module(0, map, mod, &s_module_base, &s_module_end) != 0) {
        s_module_base = mem_base();
        s_module_end  = s_module_base ? s_module_base + 0x2000000ULL : 0;
    }
    if (!s_module_base) return -2;

    uint64_t moff = cfg_u64("matrix_off", 0);
    if (moff) s_matrix_va = s_module_base + moff;

    if (!s_matrix_va) {
        const char *sig = cfg_str("matrix_sig", "");
        if (*sig) {
            uint64_t hits[8] = {0};
            if (scan_aob(0, s_module_base, s_module_end - s_module_base, sig, hits, 8) > 0)
                s_matrix_va = hits[0];
        }
    }

    uint64_t loff = cfg_u64("list_off", 0);
    if (loff) s_list_va = s_module_base + loff;

    s_transpose = (int)cfg_u64("w2s_transpose", 0);
    if (!s_list_va) return -3;
    return 0;
}

int esp_update(esp_shared_t *sh, float sw, float sh_h)
{
    if (!s_matrix_va || !s_list_va) return -1;

    float vp[16];
    read_view_matrix(vp);
    if (vp[0] == 0.0f && vp[5] == 0.0f && vp[10] == 0.0f) return -2;

    int stride  = (int)cfg_u64("list_stride", 8);
    int max_ent = (int)cfg_u64("list_max", ESP_MAX_ENT);
    if (max_ent > ESP_MAX_ENT) max_ent = ESP_MAX_ENT;
    float maxd  = (float)cfg_i64("max_distance", 400);
    float headY = (float)cfg_i64("head_offset_mm", 1750) / 1000.0f;
    vec3_t cam  = {0, 0, 0};

    uint64_t list = s_list_va;
    for (int i = 0; i < 4; i++) {
        char k[32];
        snprintf(k, sizeof(k), "list_chain_%d", i);
        uint64_t off = cfg_u64(k, 0);
        if (!off) break;
        list = mem_read_ptr(list + off);
        if (!list) return -3;
    }

    int out = 0;
    for (int i = 0; i < max_ent; i++) {
        uint64_t obj = mem_read_ptr(list + (uint64_t)i * stride);
        if (!obj || (obj >> 48) != 0) continue;

        esp_ent_t e;
        memset(&e, 0, sizeof(e));
        if (!read_entity(obj, &e, maxd, cam)) continue;

        vec3_t pos = { e.head[0], e.head[1], e.feet[0] };
        float hx, hy, fx, fy;
        if (!esp_w2s(vp, pos.x, pos.y + headY, pos.z, sw, sh_h, &hx, &hy)) continue;
        if (!esp_w2s(vp, pos.x, pos.y,          pos.z, sw, sh_h, &fx, &fy)) continue;

        float h = fy - hy;
        if (h < 4.0f || h > sh_h) continue;
        float w = h * 0.52f;

        esp_ent_t *t = &sh->ent[out++];
        t->visible  = 1;
        t->distance = e.distance;
        t->hp       = e.hp;
        t->head[0]  = hx;  t->head[1] = hy;
        t->feet[0]  = fx;  t->feet[1] = fy;
        t->box[0]   = fx - w * 0.5f;
        t->box[1]   = hy;
        t->box[2]   = fx + w * 0.5f;
        t->box[3]   = fy;
        memcpy(t->name, e.name, sizeof(t->name));
        if (out >= ESP_MAX_ENT) break;
    }
    return out;
}
