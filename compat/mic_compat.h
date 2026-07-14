/*
 * mic_compat.h - compatibility shims to build the KNC (x100) MPSS driver on
 * modern Linux kernels. Force-included into every translation unit via Kbuild
 * (subdir-ccflags-y += -include .../mic_compat.h).
 *
 * Added for the Linux 6.17 port. Pure, version-guarded macro shims: each is
 * gated on LINUX_VERSION_CODE so the tree still builds on the older kernels it
 * used to target. See mpss-kernel-diagnosis.md for the full rationale.
 *
 * NOTE: classes that cannot be shimmed here are fixed at their call sites:
 *   - class_create() / eventfd_signal(): still declared by the kernel with a
 *     new arity, so a force-included function-like macro would mangle the
 *     kernel's own prototype. Fixed inline instead.
 *   - proc_ops, timespec64, set_fs, get_user_pages, vm_flags, bd_inode,
 *     f_count: structural changes, fixed inline.
 */
#ifndef MIC_COMPAT_H
#define MIC_COMPAT_H

#include <linux/version.h>

/* 5.8: mm_struct.mmap_sem was renamed to mmap_lock (a struct rw_semaphore, so
 * the existing down/up_{read,write}[_trylock](&mm->mmap_sem) calls keep working
 * once the field name is remapped). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 8, 0)
#define mmap_sem mmap_lock
#endif

/* 6.8: MAX_ORDER was renamed to MAX_PAGE_ORDER; 6.4 also made it inclusive.
 * The driver assumes the pre-6.4 *exclusive* MAX_ORDER, so add 1 to preserve
 * the original numeric value (largest usable order + 1). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 8, 0)
#define MAX_ORDER (MAX_PAGE_ORDER + 1)
#endif

/* 5.18: the legacy PCI DMA API was removed. Remap onto the generic DMA API.
 * These symbols no longer exist in any kernel header, so the macros are safe. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 18, 0)
#define PCI_DMA_BIDIRECTIONAL	DMA_BIDIRECTIONAL
#define PCI_DMA_TODEVICE	DMA_TO_DEVICE
#define PCI_DMA_FROMDEVICE	DMA_FROM_DEVICE
#define PCI_DMA_NONE		DMA_NONE
#define pci_map_single(pdev, p, sz, dir) \
	dma_map_single(&(pdev)->dev, (p), (sz), (dir))
#define pci_unmap_single(pdev, a, sz, dir) \
	dma_unmap_single(&(pdev)->dev, (a), (sz), (dir))
#define pci_map_page(pdev, pg, off, sz, dir) \
	dma_map_page(&(pdev)->dev, (pg), (off), (sz), (dir))
#define pci_unmap_page(pdev, a, sz, dir) \
	dma_unmap_page(&(pdev)->dev, (a), (sz), (dir))
#define pci_map_sg(pdev, sg, n, dir) \
	dma_map_sg(&(pdev)->dev, (sg), (n), (dir))
#define pci_unmap_sg(pdev, sg, n, dir) \
	dma_unmap_sg(&(pdev)->dev, (sg), (n), (dir))
#define pci_dma_mapping_error(pdev, a) \
	dma_mapping_error(&(pdev)->dev, (a))
#define pci_dma_sync_single_for_cpu(pdev, a, sz, dir) \
	dma_sync_single_for_cpu(&(pdev)->dev, (a), (sz), (dir))
#define pci_dma_sync_single_for_device(pdev, a, sz, dir) \
	dma_sync_single_for_device(&(pdev)->dev, (a), (sz), (dir))
#endif

/* 5.17: PDE_DATA() was renamed to pde_data(). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 17, 0)
#define PDE_DATA(inode) pde_data(inode)
#endif

/* 6.16: from_timer() -> timer_container_of(); del_timer_sync() -> timer_delete_sync().
 * Both old spellings were removed, so nothing else declares them. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 16, 0)
#ifndef from_timer
#define from_timer(var, callback_timer, timer_fieldname) \
	timer_container_of(var, callback_timer, timer_fieldname)
#endif
#define del_timer_sync(t) timer_delete_sync(t)
#endif

/* 5.9: smp_read_barrier_depends() was removed (now implied by READ_ONCE()). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 9, 0)
#ifndef smp_read_barrier_depends
#define smp_read_barrier_depends() do { } while (0)
#endif
#endif

/* random_ether_addr() was removed in favour of eth_random_addr(). */
#ifndef random_ether_addr
#define random_ether_addr(addr) eth_random_addr(addr)
#endif

/* 5.18: pci_set_dma_mask()/pci_set_consistent_dma_mask() removed. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 18, 0)
#define pci_set_dma_mask(pdev, mask) \
	dma_set_mask(&(pdev)->dev, (mask))
#define pci_set_consistent_dma_mask(pdev, mask) \
	dma_set_coherent_mask(&(pdev)->dev, (mask))
#endif

/* 5.6: ioremap_nocache() removed (plain ioremap() is already uncached). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 6, 0)
#ifndef ioremap_nocache
#define ioremap_nocache(addr, size) ioremap((addr), (size))
#endif
#endif

/* 5.9: read_barrier_depends() removed (implied by READ_ONCE()). */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 9, 0)
#ifndef read_barrier_depends
#define read_barrier_depends() do { } while (0)
#endif
#endif

/* 5.6: proc_create*() takes const struct proc_ops* instead of file_operations*.
 * The driver's proc seq-file fops are converted to MIC_PROC_OPS_T with these
 * field-name shims (mic_pop_* expands after the '.', e.g. .mic_pop_open ->
 * .proc_open). Only proc fops use these; debugfs fops keep file_operations. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 6, 0)
#define MIC_PROC_OPS_T	struct proc_ops
#define mic_pop_open	proc_open
#define mic_pop_read	proc_read
#define mic_pop_write	proc_write
#define mic_pop_lseek	proc_lseek
#define mic_pop_release	proc_release
#else
#define MIC_PROC_OPS_T	struct file_operations
#define mic_pop_open	open
#define mic_pop_read	read
#define mic_pop_write	write
#define mic_pop_lseek	llseek
#define mic_pop_release	release
#endif

/* 6.4 / 6.8: class_create() and eventfd_signal() changed arity but are still
 * declared by the kernel, so shadowing them with a force-included function-like
 * macro would mangle the prototype. Call these wrappers at the (few) sites. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
#define mic_class_create(name) class_create(name)
#else
#define mic_class_create(name) class_create(THIS_MODULE, (name))
#endif

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 8, 0)
#define mic_eventfd_signal(ctx, n) eventfd_signal(ctx)
#else
#define mic_eventfd_signal(ctx, n) eventfd_signal((ctx), (n))
#endif

#endif /* MIC_COMPAT_H */
