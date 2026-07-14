# Как выполнен порт на ядро 6.17

Что именно менялось в драйвере KNC (x100), чтобы он собирался на ядре 6.17.
Диагностика первопричин (почему 361 ошибка ≠ катастрофа, карта поломок по
классам) — в [`DIAGNOSIS.md`](DIAGNOSIS.md); здесь — сами правки.

---

## Методика (три уровня)

1. **Force-include compat-заголовок.** В `Kbuild` добавлена строка
   `subdir-ccflags-y += -include $(M)/include/mic_compat.h`, поэтому шим-заголовок
   попадает в **каждый** translation unit без правки исходников. Внутри — только
   макро-шимы, каждый под `#if LINUX_VERSION_CODE >= KERNEL_VERSION(...)`, так
   что на старых ядрах шим не активируется и дерево по-прежнему собирается.
   Сюда ушло всё, что выражается макросом: `mmap_sem`→`mmap_lock`, PCI-DMA API,
   `MAX_ORDER`, `PDE_DATA`, таймеры, `ioremap_nocache`, поля `proc_ops`.

2. **Правки по месту (call-site).** То, что макросом закрыть нельзя —
   структурные изменения сигнатур и типов: `proc_ops`, `timespec64`,
   `set_fs`→`kernel_read/write`, новый `get_user_pages`, `vm_flags_set()`,
   сигнатуры `mmu_notifier`, `tty_operations`, `bin_attribute` (const),
   `f_count`→`file_count()`, `bd_inode`→`bdev_nr_bytes()`.
   Все такие места помечены комментарием `[PORT->6.17]`.

3. **Отключение необязательного.** `host/vmcore.c` — ридер краш-дампов карты —
   даёт ~60 ошибок и **не нужен** для загрузки/работы карты. Убран из сборки,
   вызов заглушён.

### Почему обёртки, а не переопределение

`class_create()` и `eventfd_signal()` сменили арность, но ядро всё ещё
объявляет их своим прототипом. Force-included функциональный макрос
`#define class_create(...)` изуродовал бы прототип самого ядра. Поэтому
заведены **обёртки с другим именем** — `mic_class_create()` /
`mic_eventfd_signal()` — и вызываются в тех немногих местах, где нужно.

---

## Таблица: изменение ядра → правка

| Изменение в ядре | С версии | Где чинится | Как |
|---|---|---|---|
| `mmap_sem` → `mmap_lock` | 5.8 | compat | `#define mmap_sem mmap_lock` (поле — `rw_semaphore`, вызовы не меняются) |
| `MAX_ORDER` → `MAX_PAGE_ORDER` (+стал inclusive) | 6.4/6.8 | compat | `#define MAX_ORDER (MAX_PAGE_ORDER + 1)` — сохранить прежнее число |
| legacy PCI DMA API удалён | 5.18 | compat | `pci_map_*`→`dma_map_*(&(pdev)->dev,…)`, `PCI_DMA_*`→`DMA_*` |
| `pci_set_dma_mask` / `_consistent_` | 5.18 | compat | `dma_set_mask` / `dma_set_coherent_mask` |
| `proc_create*` → `struct proc_ops` | 5.6 | compat + место | `MIC_PROC_OPS_T` + поля `.mic_pop_*` → `.proc_*` |
| `PDE_DATA` → `pde_data` | 5.17 | compat | `#define PDE_DATA(i) pde_data(i)` |
| `from_timer` / `del_timer_sync` убраны | 6.16 | compat | `timer_container_of` / `timer_delete_sync` |
| `ioremap_nocache` убран | 5.6 | compat | `#define ioremap_nocache ioremap` |
| `smp_read_barrier_depends` / `read_barrier_depends` | 5.9 | compat | пустой шим (подразумевается `READ_ONCE()`) |
| `random_ether_addr` → `eth_random_addr` | — | compat | макрос |
| `eventfd_signal` — 1 аргумент | 6.8 | обёртка | `mic_eventfd_signal()` |
| `class_create` без owner | 6.4 | обёртка | `mic_class_create()` |
| `set_fs`/`KERNEL_DS` удалены | 5.10–5.18 | место | `kernel_read()` / `copy_from_kernel_nofault()` |
| `get_user_pages` сменил сигнатуру | 5.9/6.5 | место | новый прототип (без `tsk`/`vmas`) |
| `vma->vm_flags` только на чтение | 6.3 | место | `vm_flags_set()` / `vm_flags_clear()` |
| `timeval`/`timespec` (Y2038) | 5.6 | место | `timespec64`, `__kernel_old_timeval` |
| `tty_operations` сигнатуры + `tty_alloc_driver` | 5.x/6.x | место | новые прототипы, `tty_driver_kref_put` |
| `bin_attribute` колбэки/массивы — `const` | 6.13 | место | `const struct bin_attribute *` |
| `struct file.f_count` → `f_ref` | 6.13 | место | аксессор `file_count()` |
| `block_device.bd_inode` убран | 6.11 | место | `bdev_nr_bytes()` / `file_bdev()` |
| `vfs_read`/`vfs_write` не экспортируются | — | место | `kernel_read()` / `kernel_write()` |
| `mmu_notifier` — `const … range *`, возвращает int | 5.0/6.6 | место | новые сигнатуры, `.arch_invalidate_secondary_tlbs` |

---

## Пофайлово (ветка `linux-6.17-port`, 19 файлов)

| Файл | Правка |
|---|---|
| `Kbuild` | `-include include/mic_compat.h`; отключён `host/vmcore.o` |
| `include/mic_compat.h` | **НОВЫЙ** — все compat-шимы (см. `compat/mic_compat.h`) |
| `host/uos_download.c` | заглушка `vmcore_create` (фича отключена) |
| `host/linux.c` | убран `set_fs`; `kernel_read`; `mic_class_create`; const `devnode` |
| `host/tools_support.c` | `timeval`→`__kernel_old_timeval`; новый `get_user_pages` |
| `host/acptboot.c` | `timespec64` (⚠ формат времени уходит на карту по SCIF) |
| `host/linpsmi.c` | `const` `bin_attribute` |
| `host/linvcons.c` | новые сигнатуры `tty`; `tty_alloc_driver`; `tty_driver_kref_put` |
| `host/vhost/mic_blk.c` | `file_count()`; `bdev_nr_bytes()`; `kernel_read/write` |
| `host/vhost/vhost.h` | `mic_eventfd_signal()` |
| `micscif/micscif_api.c` | `vm_flags_set()`; новый `get_user_pages` |
| `micscif/micscif_fd.c` | `file_count()` |
| `micscif/micscif_rma.c` | `mmu_notifier` → `.arch_invalidate_secondary_tlbs` |
| `micscif/micscif_main.c` | `mic_class_create()` |
| `micscif/micscif_debug.c` | `proc_ops` (поля `mic_pop_*`) |
| `micscif/micscif_select.c` | блок-шим `timespec`→`timespec64` (`ktime_get_ts64` и т.д.) |
| `dma/mic_dma_lib.c` | `proc_ops` |
| `mpssboot/mpssboot.c` | `mic_class_create()` |
| `pm_scif/pm_scif.c` | `mic_class_create()` |

Сборка: `make MIC_CARD_ARCH=k1om` → `mic.ko`, 0 ошибок.
