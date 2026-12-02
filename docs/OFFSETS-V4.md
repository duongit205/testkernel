# OFFSETS v4 — áp dump IL2CPP vào FF Kernel

Tài liệu này ghi **đúng những gì đã sửa trong v4** và **cách điền nốt 2 offset còn thiếu**
(toạ độ + máu) trong 1 lần chạy trên máy.

Nguồn số liệu: `dump.cs` (43.420 class / 333.790 method) + `global-metadata v31` của
chính bản Free Fire VN bạn gửi, và **disassemble trực tiếp `UnityFramework`** để kiểm
từng offset (không đoán).

---

## 1. Chuỗi truy cập đã xác định (v4 dùng chuỗi này)

```
UnityFramework + 0xBB4D150          -> Il2CppClass*  (GameFacade)
        + 0xB8                       -> static_fields
        + 0x8                        -> CurrentMatchGame (MatchGame*)
MatchGame + 0xC0                     -> Dictionary<uint, ReplicationEntity>
        dict + 0x18 (entries array) / dict + 0x20 (count)
        entry[i] + 0x10              -> object
        object + 0x0                 -> Il2CppClass*  -> +0x10 = tên class
```

| Giá trị | Ý nghĩa | Kiểm bằng |
|---|---|---|
| `gamefacade_class_slot = 0xBB4D150` | slot metadata chứa `Il2CppClass*` của GameFacade | `GameFacade.set_ProxyGameServerPort` (RVA 0x59150BC): `ldr x0,[slot]; ldr x8,[x0,#0xB8]; str w1,[x8,#0xA0]` |
| `il2cppclass_static_fields = 0xB8` | `Il2CppClass.static_fields` | như trên (field `m_ProxyGameServerPort` đúng offset 0xA0 trong dump) |
| `gf_current_matchgame = 0x8` | `GameFacade.CurrentMatchGame` | field list trong dump |
| `gf_local_userid = 0x58` | `GameFacade.LocalPlayerUserID` | field list trong dump |
| `matchgame_rep_dict = 0xC0` | `m_ReplicationEntitis` | `MatchGame.RegisterRepEntity` (0x5A9EB0C) / `GetRepEntity` (0x5A9EDB8) đều `ldr x0,[x20,#0xC0]` |
| `player_userid = 0x3F8` | `Player.UserID` (ulong) | `Player.get_UserID` (0x563229C): `ldr x0,[x19,#0x3F8]` |
| `player_dead = 0x7C` | `AttackableEntity.IsDead` | `get_IsDead` (0x58C5F6C): `ldrb w0,[x19,#0x7C]` |
| `player_team = 0x434` | `TeamModeID` | field list trong dump |
| `player_name = 0x498` | `OriginalNickName` (string) | field list trong dump |
| `player_transform = 0x58` | `Entity.m_CachedTransform` | field list trong dump |

Các offset Dictionary/array (`0x18/0x20/0x18/0x10`, array data `0x20`) là layout chuẩn
của IL2CPP cho Unity 2021/2022 — đã đối chiếu với code `Dictionary<uint,ReplicationEntity>`
trong binary (`ldr x8,[dict+0x18]; ldr w9,[x8+0x18]` = entries + max_length của array).

**Lọc entity:** mỗi object lấy `klass` ở `+0x0`, đọc `klass->name` ở `+0x10`, chỉ nhận
object có tên `Player`. Nhờ vậy không cần biết trước class pointer, và tự loại đạn /
level object / xe ra khỏi danh sách.

---

## 2. Cái còn thiếu và cách lấy (1 lần, ~2 phút)

Hai thứ **không có trong dump** vì FF không giữ chúng ở field managed:

* **Toạ độ thế giới** — Unity giữ ở `Transform` native (dump chỉ cho biết
  `Entity.m_CachedTransform` ở `+0x58`, còn giá trị nằm trong engine).
* **Máu** — Player không có field `ushort hp` trực tiếp; máu đi qua replication
  (`m_PRIDataPool`) và event `m_PlayerHPChangeEvt`.

### 2.1 Bật probe

Trong `offsets.conf` để:

```
probe         = 1
probe_vec     = 0xD0, 0x214, 0x238, 0x270, 0x344, 0x52C
probe_hp_from = 0x80
probe_hp_to   = 0x800
```

6 offset trong `probe_vec` là **tất cả Vector3 mà struct Player có** (lấy từ dump):
`0xD0, 0x214, 0x238, 0x270, 0x344, 0x52C`.

### 2.2 Chạy

1. Mở app → **LAUNCH GAME** → vào trận (phải vào tới sân, không phải lobby).
2. Xem log:

```bash
tail -f /tmp/ffkerneld.log
```

Sẽ thấy:

```
[esp] GameFacade klass=0x... static=0x... matchgame=0x... uid=1234567890
[esp] Player klass = 0x...
[probe] ---- player uid=1234567890 team=3 name=TenCuaBan obj=0x... ----
[probe]   vec @0xd0   = (0.00, 0.00, 0.00)
[probe]   vec @0x214  = (312.55, 1.20, -880.41)      <- ví dụ
[probe]   vec @0x238  = (0.00, 0.00, 0.00)
[probe]   ...
[probe]   cap u16 @0x4a8: 87 / 100
[probe]   cap u16 @0x5c2: 87 / 100
[probe]   Transform=0x... native=0x...
```

### 2.3 Chọn offset

* **Toạ độ**: nhìn 6 dòng `vec`. Cái nào **đổi liên tục khi bạn chạy** và có giá trị
  giống toạ độ trên bản đồ (x/z vài trăm đến vài nghìn, y quanh 0–200) → chính nó.
  Điền vào `offsets.conf`:

  ```
  ent_pos = 0x214
  ```

  Nếu Vector3 đó nằm sau 1 con trỏ (giá trị đọc ra toàn số vô nghĩa), thêm hop:

  ```
  ent_pos_chain_0 = 0x2D0     # Player -> X
  ent_pos         = 0x40      # X + 0x40 = Vector3
  ```

* **Máu**: bắn nhau cho mất máu rồi xem log, dòng `cap u16` nào **giảm dần** (kiểu
  87/100 → 62/100) chính là máu. Điền:

  ```
  ent_hp  = 0x4a8
  hp_type = 1        # 1 = uint16, 0 = int32, 2 = float
  hp_max  = 100
  ```

Xong thì `probe = 0` cho nhẹ log.

---

## 3. Ma trận camera (view-projection)

v4 có 3 cách, ưu tiên từ trên xuống:

1. `matrix_off = 0x...` — bạn tự pin (nhanh nhất, không quét).
2. `matrix_sig = "..."` — AOB pattern (nếu bạn tìm trong IDA bằng `script.json`).
3. `matrix_auto = 1` — daemon tự quét `__DATA`/`__DATA_CONST` của UnityFramework tìm
   ma trận 16 float thoả:
   * `|m3,m7,m11| ≈ 1` (hàng w = hướng -forward của camera), `m15 ≈ 0`
   * độ dài hàng 0 / hàng 1 = `1/(aspect·tan)` và `1/tan` (tỉ lệ = 1/aspect)

   Log ra:

   ```
   [esp] matrix auto: VA=0x...  matrix_off=0x...  (score 4)
   [esp] cap nhat offsets.conf: matrix_off = 0x...
   ```

   Điền lại số đó vào `matrix_off` để lần sau khỏi quét (quét ~20MB nên hơi chậm).

Lưu ý: `w2s_transpose = 0` mới đúng cho Unity (Matrix4x4 lưu **column-major**:
hàng 0 = `m[0], m[4], m[8], m[12]`). Nếu box bị "trôi"/lật thì đổi sang 1 để thử.

---

## 4. Đọc log để biết hỏng ở đâu

| Log | Nghĩa | Xử lý |
|---|---|---|
| `module UnityFramework: 0x... .. 0x...` | tìm được module | ok |
| `il2cpp loi -3` | chưa đọc được `static_fields` (GameFacade chưa init) | đang ở lobby/login → vào trận |
| `il2cpp loi -2` | slot `0xBB4D150` rỗng | sai bản game (đã update) → phải dump lại |
| `dict=-5` / `count = 0` | `CurrentMatchGame` null | chưa vào trận |
| `Player klass = 0x...` không xuất hiện | dict không có object tên `Player` | đang ở lobby, hoặc bản game đổi tên class |
| `matrix auto: khong tim thay` | không thấy VP trong `__DATA` | pin `matrix_off` bằng IDA, hoặc dùng `matrix_sig` |
| `count > 0` nhưng không thấy box | `ent_pos` sai / chưa điền | làm mục 2 |

---

## 5. Giới hạn — nói thẳng

* Toàn bộ code C của daemon đã **syntax-check sạch** (`gcc -fsyntax-only -Wall -Wextra`,
  0 warning) nhưng **chưa chạy trên máy thật** (không có iOS SDK + thiết bị ở đây).
* Chuỗi `GameFacade → MatchGame → dictionary` là **đúng theo dump**, nhưng chỉ chạy khi
  game đã vào trận (lúc lobby `CurrentMatchGame` là null) — đây là hành vi đúng, không
  phải lỗi.
* Toạ độ/máu: **bắt buộc probe 1 lần**, vì chúng nằm trong engine native chứ không có
  trong metadata.
* Không hook, không ghi vào game: chỉ `kread` để vẽ.
* Đọc toạ độ qua `Transform` native là bước tiếp theo **nếu** cả 6 ứng viên `Vector3`
  đều vô dụng. Lúc đó gửi mình log `[probe] Transform=... native=...` + 256 byte đầu của
  vùng native đó (`kread` ra hex), mình bóc layout `TransformHierarchy` cho.
