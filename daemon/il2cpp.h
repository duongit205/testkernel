// daemon/il2cpp.h — lớp phân giải IL2CPP (v4)
//
// Toàn bộ offset trong file này lấy từ dump của CHÍNH bản Free Fire VN đang chơi
// (UnityFramework 208MB + global-metadata v31, Unity 2022), không phải đoán:
//
//   GameFacade  (TypeDefIndex 12379)
//     slot metadata của class : UnityFramework + 0xBB4D150   -> Il2CppClass*
//     Il2CppClass.static_fields: +0xB8
//     GameFacade.CurrentMatchGame (static): +0x8
//     GameFacade.LocalPlayerUserID (static): +0x58
//
//   MatchGame (TypeDefIndex 12386)
//     m_ReplicationEntitis (Dictionary<uint, ReplicationEntity>): +0xC0
//
//   Player (TypeDefIndex 31768)
//     Entity.m_CachedTransform: +0x58
//     AttackableEntity.IsDead  : +0x7C
//     UserID                   : +0x3F8
//     TeamModeID               : +0x434
//     OriginalNickName (string): +0x498
//
// Đã kiểm bằng cách disassemble chính binary:
//   GameFacade.set_ProxyGameServerPort (RVA 0x59150BC)  -> static_fields = 0xB8,field 0xA0
//   AttackableEntity.get_IsDead       (RVA 0x58C5F6C)  -> IsDead = +0x7C
//   Player.get_UserID                 (RVA 0x563229C)  -> UserID = +0x3F8
//   MatchGame.RegisterRepEntity       (RVA 0x5A9EB0C)  -> dict   = +0xC0
#ifndef IL2CPP_H
#define IL2CPP_H

#include <stdint.h>

/* Kiểu đọc bộ nhớ: dùng mem_* của daemon */
int  il_attach(int pid);                 /* gắn pmap của game + nạp module base */
void il_set_module(uint64_t base, uint64_t end);

int  il_init(void);                      /* đọc slot GameFacade -> Il2CppClass*   */

uint64_t il_class_slot(void);            /* VA của slot metadata (debug)          */
uint64_t il_class_ptr(void);             /* Il2CppClass* của GameFacade           */
uint64_t il_static_fields(void);         /* static_fields của GameFacade          */

uint64_t il_current_matchgame(void);     /* GameFacade.CurrentMatchGame           */
uint64_t il_local_userid(void);          /* GameFacade.LocalPlayerUserID          */

/* Tên class của một object (đọc klass->name). Trả 0 nếu đọc được. */
int  il_object_class_name(uint64_t obj, char *out, int outsz);

/* Đọc System.String -> UTF-8 (cắt theo outsz). Trả 0 nếu OK. */
int  il_read_string(uint64_t str_obj, char *out, int outsz);

#endif
