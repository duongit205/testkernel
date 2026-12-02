// Test harness: giả lập bộ nhớ game + config để chạy esp_resolve/esp_update
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "mem.h"
#include "cfg.h"
#include "scan.h"
#include "esp.h"
#include "esp_ipc.h"

uint64_t g_kernel_base, g_allproc, g_kernproc;

static uint8_t MEM[0x20000];

/* ---------- mem stubs ---------- */
int mem_init(void){return 0;}
uint64_t mem_proc_by_pid(int pid){(void)pid;return 0x9000;}
int mem_pid_of(uint64_t p){(void)p;return 0;}
uint64_t mem_task_of(uint64_t p){(void)p;return 0x9100;}
uint64_t mem_pmap_of_task(uint64_t t){(void)t;return 0x9200;}
uint64_t mem_va_to_pa(uint64_t pm, uint64_t va){(void)pm;return va;}
int mem_read(uint64_t pm, uint64_t va, void *buf, size_t len){
    (void)pm;
    if (va + len > sizeof(MEM)) return 0;
    memcpy(buf, MEM + va, len);
    return (int)len;
}
int mem_write(uint64_t pm, uint64_t va, const void *buf, size_t len){
    (void)pm;
    if (va + len > sizeof(MEM)) return 0;
    memcpy(MEM + va, buf, len);
    return (int)len;
}
int mem_attach(int pid){(void)pid;return 0;}
uint64_t mem_base(void){return 0;}
uint64_t mem_pmap(void){return 0x9200;}
int mem_find_module(const char *n, uint64_t *s, uint64_t *e){(void)n;*s=0x100;*e=0x20000;return 0;}
int mem_peek(uint64_t va, void *buf, size_t len){ return mem_read(0, va, buf, len) == (int)len ? (int)len : 0; }
uint64_t mem_read64(uint64_t va){uint64_t v=0;mem_peek(va,&v,8);return v;}
uint32_t mem_read32(uint64_t va){uint32_t v=0;mem_peek(va,&v,4);return v;}
int32_t  mem_read_i32(uint64_t va){int32_t v=0;mem_peek(va,&v,4);return v;}
float    mem_read_f32(uint64_t va){float v=0;mem_peek(va,&v,4);return v;}
uint64_t mem_read_ptr(uint64_t va){return mem_read64(va);}
int mem_read_str(uint64_t va, char *o, size_t n){ (void)va;(void)o;(void)n; return -1; }
int mem_read_cs(uint64_t va, char *o, size_t n){ (void)va;(void)o;(void)n; return -1; }
int mem_self_test(char *m, size_t n){ snprintf(m,n,"fake"); return 0; }

/* ---------- cfg stubs ---------- */
static struct { const char *k; uint64_t v; } TABLE[] = {
    {"gamefacade_class_slot", 0x100},
    {"il2cppclass_static_fields", 0xB8},
    {"il2cppclass_name", 0x10},
    {"gf_current_matchgame", 0x8},
    {"gf_local_userid", 0x58},
    {"matchgame_rep_dict", 0xC0},
    {"dict_entries", 0x18},
    {"dict_count", 0x20},
    {"dict_entry_stride", 0x18},
    {"dict_entry_value", 0x10},
    {"array_data", 0x20},
    {"player_userid", 0x3F8},
    {"player_team", 0x434},
    {"player_name", 0x498},
    {"player_dead", 0x7C},
    {"player_transform", 0x58},
    {"ent_pos", 0x214},
    {"ent_hp", 0x300},
    {"hp_type", 1},
    {"hp_max", 100},
    {"matrix_off", 0x8000},
    {"matrix_auto", 0},
    {"w2s_transpose", 0},
    {"list_max", 64},
    {"head_offset_mm", 1650},
    {"max_distance", 800},
    {"skip_dead", 1},
    {"skip_self", 1},
    {"team_mode", 0},
    {"probe", 1},
    {"probe_hp_from", 0x80},
    {"probe_hp_to", 0x800},
    {NULL, 0}
};
static const char *STRTAB[][2] = {
    {"player_class_name", "Player"},
    {"unity_module", "UnityFramework"},
    {"matrix_sig", ""},
    {"probe_vec", "0xD0, 0x214"},
    {"probe_hp", ""},
    {NULL, NULL}
};
int cfg_load(const char *p){(void)p;return 0;}
int cfg_has(const char *k){for(int i=0;TABLE[i].k;i++) if(!strcmp(TABLE[i].k,k)) return 1;return 0;}
uint64_t cfg_u64(const char *k, uint64_t d){for(int i=0;TABLE[i].k;i++) if(!strcmp(TABLE[i].k,k)) return TABLE[i].v;return d;}
int64_t cfg_i64(const char *k, int64_t d){return (int64_t)cfg_u64(k,(uint64_t)d);}
const char *cfg_str(const char *k, const char *d){
    for(int i=0;STRTAB[i][0];i++) if(!strcmp(STRTAB[i][0],k)) return STRTAB[i][1];
    return d;
}
void cfg_dump(void){}

int scan_aob(uint64_t pm,uint64_t s,uint64_t z,const char *sig,uint64_t *o,int m){(void)pm;(void)s;(void)z;(void)sig;(void)o;(void)m;return 0;}
int scan_find_module(uint64_t pm,uint64_t tm,const char *n,uint64_t *s,uint64_t *e){(void)pm;(void)tm;(void)n;(void)s;(void)e;return -1;}

/* ---------- helpers dựng bộ nhớ giả ---------- */
static void put64(uint64_t va, uint64_t v){ memcpy(MEM+va,&v,8); }
static void put32(uint64_t va, uint32_t v){ memcpy(MEM+va,&v,4); }
static void put16(uint64_t va, uint16_t v){ memcpy(MEM+va,&v,2); }
static void putstr(uint64_t where, const char *s){ strcpy((char*)MEM+where, s); }
static void put_cs_string(uint64_t objva, const char *s, uint64_t strva)
{
    put64(objva, 0x1100);        /* klass */
    put64(objva, 0);             /* placeholder */
    int n = (int)strlen(s);
    put32(strva + 0x10, (uint32_t)n);
    for (int i = 0; i < n; i++) put16(strva + 0x14 + i*2, (uint16_t)s[i]);
    put64(objva, 0x1100);
}

int main(void)
{
    memset(MEM, 0, sizeof(MEM));

    /* GameFacade class: slot 0x200 -> klass 0x1000, name "GameFacade" */
    put64(0x200, 0x1000);
    put64(0x1000 + 0x10, 0x1300);
    putstr(0x1300, "GameFacade");
    put64(0x1000 + 0xB8, 0x2000);        /* static_fields */
    put64(0x2000 + 0x8, 0x3000);         /* CurrentMatchGame */
    put64(0x2000 + 0x58, 999);           /* LocalPlayerUserID = 999 */

    /* MatchGame -> dict 0x4000 */
    put64(0x3000 + 0xC0, 0x4000);
    put64(0x4000 + 0x18, 0x5000);        /* entries array */
    put32(0x4000 + 0x20, 3);             /* count = 3 (2 player + 1 rác) */

    uint64_t data = 0x5000 + 0x20;
    /* entry 0: Player A */
    put64(data + 0*0x18 + 0x10, 0x6000);
    /* entry 1: object khác (class NotPlayer) — phải bị lọc */
    put64(data + 1*0x18 + 0x10, 0x6800);
    /* entry 2: Player B (chính mình, uid 999) */
    put64(data + 2*0x18 + 0x10, 0x7000);

    /* klass Player = 0x1100, name "Player" */
    put64(0x1100 + 0x10, 0x1200);
    putstr(0x1200, "Player");
    put64(0x1100 + 0x00, 0);             /* image */
    /* klass NotPlayer = 0x2100 */
    put64(0x2100 + 0x10, 0x2200);
    putstr(0x2200, "NotPlayer");

    /* --- Player A: uid 12345, team 3, name "Alice", hp 87/100, pos (100,5,-400) --- */
    put64(0x6000, 0x1100);
    put64(0x6000 + 0x3F8, 12345);
    put32(0x6000 + 0x434, 3);
    put16(0x6000 + 0x300, 87);
    put16(0x6000 + 0x302, 100);
    float p[3] = {100.0f, 5.0f, -400.0f};
    memcpy(MEM + 0x6000 + 0x214, p, sizeof(p));
    /* name string "Alice" */
    put64(0x6000 + 0x498, 0x6500);
    put32(0x6500 + 0x10, 5);
    const char *al = "Alice";
    for (int i = 0; i < 5; i++) put16(0x6500 + 0x14 + i*2, (uint16_t)al[i]);

    /* --- obj rác --- */
    put64(0x6800, 0x2100);

    /* --- Player B (mình): uid 999, team 3, pos (100,5,-300) --- */
    put64(0x7000, 0x1100);
    put64(0x7000 + 0x3F8, 999);
    put32(0x7000 + 0x434, 3);
    float pb[3] = {100.0f, 5.0f, -300.0f};
    memcpy(MEM + 0x7000 + 0x214, pb, sizeof(pb));

    /* --- VP matrix: camera ở (100,20,-500) nhìn về (100,5,0), fov 60, aspect 16/9 --- */
    /* column-major: m[col*4+row] */
    {
        double fov = 60.0 * M_PI / 180.0, aspect = 16.0/9.0, near = 0.1, far = 2000;
        double f = 1.0 / tan(fov/2);
        double eye[3] = {100,20,-500}, tgt[3] = {100,5,0}, up[3] = {0,1,0};
        double fw[3] = {tgt[0]-eye[0], tgt[1]-eye[1], tgt[2]-eye[2]};
        double n = sqrt(fw[0]*fw[0]+fw[1]*fw[1]+fw[2]*fw[2]);
        for (int i=0;i<3;i++) fw[i]/=n;
        double r[3] = {fw[1]*up[2]-fw[2]*up[1], fw[2]*up[0]-fw[0]*up[2], fw[0]*up[1]-fw[1]*up[0]};
        n = sqrt(r[0]*r[0]+r[1]*r[1]+r[2]*r[2]);
        for (int i=0;i<3;i++) r[i]/=n;
        double u[3] = {r[1]*fw[2]-r[2]*fw[1], r[2]*fw[0]-r[0]*fw[2], r[0]*fw[1]-r[1]*fw[0]};
        double V[4][4] = {{r[0],r[1],r[2],-(r[0]*eye[0]+r[1]*eye[1]+r[2]*eye[2])},
                          {u[0],u[1],u[2],-(u[0]*eye[0]+u[1]*eye[1]+u[2]*eye[2])},
                          {-fw[0],-fw[1],-fw[2],(fw[0]*eye[0]+fw[1]*eye[1]+fw[2]*eye[2])},
                          {0,0,0,1}};
        double P[4][4] = {{f/aspect,0,0,0},{0,f,0,0},
                          {0,0,-(far+near)/(far-near), -2*far*near/(far-near)},
                          {0,0,-1,0}};
        double VP[4][4] = {{0}};
        for (int i=0;i<4;i++) for (int j=0;j<4;j++)
            for (int k=0;k<4;k++) VP[i][j] += P[i][k]*V[k][j];
        for (int i=0;i<4;i++) for (int j=0;j<4;j++)
            ((float*)(MEM + 0x8100))[j*4 + i] = (float)VP[i][j];   /* column-major */
    }

    esp_shared_t sh;
    memset(&sh, 0, sizeof(sh));

    int rc = esp_resolve(1);
    printf("== esp_resolve = %d\n", rc);
    if (rc != 0) return 1;

    int n = esp_update(&sh, 1920.0f, 1080.0f);
    printf("== esp_update -> %d entity\n", n);
    for (uint32_t i = 0; i < sh.count || i < (uint32_t)n; i++) {
        esp_ent_t *e = (esp_ent_t *)&sh.ent[i];
        if (!e->visible) continue;
        printf("   [%u] name=%-6s team=%d self=%d hp=%d dist=%d box=(%.1f,%.1f)-(%.1f,%.1f)\n",
               i, e->name, e->team, e->self, e->hp, e->distance,
               e->box[0], e->box[1], e->box[2], e->box[3]);
    }
    return n == 1 ? 0 : 2;
}
