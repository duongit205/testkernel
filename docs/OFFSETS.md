# Tự lấy offsets (calibrate)

Không có "bộ offset vạn năng". Mỗi build iOS có layout struct kernel khác nhau, mỗi
phiên bản Free Fire có layout entity khác nhau. Đây là quy trình thực dụng.

## 0. Điều kiện

* Máy đã jailbreak **Dopamine (rootless hoặc RootHide)**, iOS 15.0–16.6.1, arm64e.
* `libkrw` hoạt động: kiểm tra có `/var/jb/usr/lib/libkrw.dylib`.
* SSH vào máy: `ssh root@<ip> -p 22` (mật khẩu mặc định `alpine`).

## 1. Kiểm kernel R/W trước khi làm bất cứ gì

```bash
cat > /var/jb/tmp/kt.c <<'EOF'
#include <stdio.h>
#include <libkrw.h>
int main(void){
  if (krw_init(NULL) != 0) { puts("krw_init FAIL"); return 1; }
  uint64_t kbase = kread64(kallsyms_find("_mh_execute_header") & ~0xFFFull);
  printf("kbase = 0x%llx\n", kbase);
  return 0;
}
EOF
clang -o /var/jb/tmp/kt /var/jb/tmp/kt.c -I/var/jb/usr/include -L/var/jb/usr/lib -lkrw
/var/jb/tmp/kt
```

`krw_init` fail → dừng lại, xử lý passcode/JB trước. Có kbase → đi tiếp.

## 2. Offsets kernel (`proc_*`, `task_*`, `vm_map_*`)

Cách nhanh nhất: lấy từ repo offset cộng đồng đúng **build number** của bạn
(`Settings → General → About → Version` ví dụ `20B101`), ví dụ các repo kiểu
`xnu-<build>-offsets` hoặc `iOS-Offsets`. Đối chiếu 3 thứ tối thiểu:

| Key | Ý nghĩa | Cách tự kiểm |
|---|---|---|
| `proc_list_next` | `proc->p_list.le_next` | walk `allproc`, `proc_pid` phải khớp pid thật |
| `proc_pid` | pid trong `struct proc` | như trên |
| `proc_task` | con trỏ `proc->task` | `kread64(proc + proc_task)` phải là địa chỉ kernel |
| `task_map` | `task->map` | `+0x28` trên đa số build arm64e |
| `vm_map_pmap` | `map->pmap` | pmap phải đọc được `ttep` |

Kiểm bằng script nhỏ: walk list, in ra 10 pid đầu, so với `ps -e`. Sai → offset sai.

## 3. Page table walk

`page_shift = 14` (16KB page, đúng cho device arm64 iOS), `start_level = 1`.
Nếu `pmap_translate` trả 0 với địa chỉ bạn biết là hợp lệ: thử `start_level = 0`
hoặc kiểm lại `pmap_ttep`. Có thể in `pte` từng level để xem bit `0x3` (valid+table).

## 4. Offset trong game (Unity IL2CPP)

1. Bật `Enable HUD`, mở Free Fire, vào trận.
2. `dmesg`/log daemon (`/tmp/ffkerneld.log`) in ra module base của `UnityFramework`.
3. Tìm **matrix view-projection**: nó là 16 float liên tiếp dạng
   `[0]≈0, [5]≈0, [11]≈0, [15]=1` và có giá trị ≈ `screen_h/2` ở hàng cuối.
   Quét vùng `.data` của UnityFramework, lọc theo pattern đó.
4. Tìm **entity list** (thường là `List<Player>` trong `GameManager`):
   `Offsets → lấy từ dump IL2CPP của đúng version game` (dùng Il2CppDumper trên
   `UnityFramework` binary của chính máy bạn) → lấy offset field `playerList`,
   `localPlayer`, `team`, `health`, `position`.
5. Điền vào `offsets.conf`, `Restart daemon`, xem `Build` tab:
   `entities` phải > 0 và `frame` ~16–30 ms.

## 5. Khi nào coi là "chạy được"

* `count > 0` khi ở trong trận.
* Box bám đúng người, không trôi khi xoay camera → `w2s_transpose` đúng (thử 0/1).
* Box cao đúng từ đầu tới chân → `head_offset_mm` đúng (mặc định 1650mm).

## 6. Sai thì hỏng cái gì

| Sai | Triệu chứng |
|---|---|
| `proc_task` / `task_map` | daemon panic hoặc reboot ngay |
| `page_shift` | `pmap_translate` trả 0 |
| `matrix_off` / layout matrix | box vẽ ở góc màn hình / tất cả về 1 điểm |
| `ent_pos` | `count = 0` (v4: không có toạ độ thì không vẽ) |
| `head_offset_mm` | box lệch lên/xuống |
