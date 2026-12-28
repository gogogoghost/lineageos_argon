/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Context-bank support for Qualcomm SMMUs whose global registers are owned
 * by firmware. Register offsets and context programming follow the upstream
 * qcom_iommu driver (Copyright 2013 ARM Limited and 2017 Red Hat).
 */

#include <linux/clk.h>
#include <linux/interrupt.h>
#include <linux/io-64-nonatomic-hi-lo.h>
#include <linux/iommu.h>
#include <linux/iopoll.h>
#include <linux/mutex.h>
#include <linux/of_address.h>
#include <linux/of_iommu.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <soc/qcom/scm.h>

#include "io-pgtable.h"

#define CB_SCTLR	0x000
#define CB_RESUME	0x008
#define CB_TTBCR2	0x010
#define CB_TTBR0	0x020
#define CB_TTBR1	0x028
#define CB_TTBCR	0x030
#define CB_CONTEXTIDR	0x034
#define CB_MAIR0	0x038
#define CB_MAIR1	0x03c
#define CB_FSR		0x058
#define CB_FAR		0x060
#define CB_TLBIASID	0x610
#define CB_TLBSYNC	0x7f0
#define CB_TLBSTATUS	0x7f4

#define FSR_FAULT	(GENMASK(31, 30) | GENMASK(8, 1))
#define SCTLR_M		BIT(0)
#define SCTLR_NSCFG	GENMASK(29, 28)
#define SCTLR_ENABLE	(BIT(12) | BIT(6) | BIT(5) | BIT(2) | BIT(1) | BIT(0))
#define TTBCR2_SEP_UPSTREAM	(7 << 15)
#define TTBR_ASID_SHIFT	48
#define CB_STRIDE	SZ_4K
#define MAX_BANKS	64
#define SMMU_CLOCKS	4
#define PGSIZES		(SZ_4K | SZ_2M | SZ_1G)

struct qcom_context_domain;

struct qcom_context_bank {
	void __iomem *base;
	struct qcom_context_smmu *smmu;
	struct qcom_context_domain *domain;
	unsigned int asid;
	bool configured;
};

struct qcom_context_smmu {
	struct device *dev;
	struct mutex attach_lock;
	struct clk *clocks[SMMU_CLOCKS];
	unsigned int active_domains;
	u32 firmware_id;
	struct qcom_context_bank *banks[MAX_BANKS];
};

struct qcom_context_domain {
	struct iommu_domain domain;
	struct io_pgtable_ops *pgtbl;
	struct device *client;
	struct io_pgtable_cfg config;
	spinlock_t lock;
};

static const struct iommu_ops qcom_context_ops;

static struct qcom_context_domain *to_context_domain(struct iommu_domain *domain)
{
	return container_of(domain, struct qcom_context_domain, domain);
}

static struct qcom_context_smmu *context_smmu(struct device *dev)
{
	if (dev->iommu_fwspec && dev->iommu_fwspec->ops == &qcom_context_ops)
		return dev->iommu_fwspec->iommu_priv;

	return NULL;
}

static void context_tlb_flush_all(void *cookie)
{
	struct qcom_context_domain *domain = cookie;
	struct iommu_fwspec *spec;
	struct qcom_context_smmu *smmu;
	unsigned int i, val;

	if (!domain->client)
		return;

	spec = domain->client->iommu_fwspec;
	smmu = spec->iommu_priv;
	for (i = 0; i < spec->num_ids; i++) {
		struct qcom_context_bank *bank = smmu->banks[spec->ids[i]];

		writel_relaxed(bank->asid, bank->base + CB_TLBIASID);
		writel_relaxed(0, bank->base + CB_TLBSYNC);
		if (readl_poll_timeout_atomic(bank->base + CB_TLBSTATUS, val,
					      !(val & 1), 0, 1000))
			dev_err_ratelimited(smmu->dev, "context %u TLB timeout\n",
					    bank->asid);
	}
}

static void context_tlb_add_flush(unsigned long iova, size_t size,
				  size_t granule, bool leaf, void *cookie)
{
	/* Invalidate the full context on sync. */
}

static const struct iommu_gather_ops context_tlb_ops = {
	.tlb_flush_all = context_tlb_flush_all,
	.tlb_add_flush = context_tlb_add_flush,
	.tlb_sync = context_tlb_flush_all,
};

static int context_enable_clocks(struct qcom_context_smmu *smmu)
{
	int index, ret;

	for (index = 0; index < SMMU_CLOCKS; index++) {
		ret = clk_prepare_enable(smmu->clocks[index]);
		if (ret)
			goto unwind;
	}
	return 0;

unwind:
	while (index--)
		clk_disable_unprepare(smmu->clocks[index]);
	return ret;
}

static void context_disable_clocks(struct qcom_context_smmu *smmu)
{
	int index;

	for (index = SMMU_CLOCKS - 1; index >= 0; index--)
		clk_disable_unprepare(smmu->clocks[index]);
}

static irqreturn_t context_fault(int irq, void *data)
{
	struct qcom_context_bank *bank = data;
	struct qcom_context_smmu *smmu = bank->smmu;
	irqreturn_t handled = IRQ_NONE;
	u32 fsr;
	u64 address;

	mutex_lock(&smmu->attach_lock);
	if (!bank->domain)
		goto out;

	fsr = readl_relaxed(bank->base + CB_FSR);
	if (!(fsr & FSR_FAULT))
		goto out;

	address = readq_relaxed(bank->base + CB_FAR);
	if (report_iommu_fault(&bank->domain->domain, bank->domain->client,
			       address, 0))
		dev_err_ratelimited(smmu->dev, "context %u fault: %08x at %llx\n",
				    bank->asid, fsr, address);
	writel_relaxed(fsr, bank->base + CB_FSR);
	writel_relaxed(1, bank->base + CB_RESUME);
	handled = IRQ_HANDLED;
out:
	mutex_unlock(&smmu->attach_lock);
	return handled;
}

static struct iommu_domain *context_domain_alloc(unsigned int type)
{
	struct qcom_context_domain *domain;

	if (type != IOMMU_DOMAIN_UNMANAGED)
		return NULL;

	domain = kzalloc(sizeof(*domain), GFP_KERNEL);
	if (!domain)
		return NULL;

	spin_lock_init(&domain->lock);
	return &domain->domain;
}

static void context_domain_free(struct iommu_domain *iommu_domain)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);

	if (WARN_ON(domain->client))
		return;

	if (domain->pgtbl)
		free_io_pgtable_ops(domain->pgtbl);
	kfree(domain);
}

static u64 context_ttbr0(struct qcom_context_domain *domain, unsigned int asid)
{
	return domain->config.arm_lpae_s1_cfg.ttbr[0] | (u64)asid << TTBR_ASID_SHIFT;
}

static void context_program_bank(struct qcom_context_domain *domain,
				 struct qcom_context_bank *bank)
{
	struct io_pgtable_cfg *cfg = &domain->config;
	void __iomem *base = bank->base;

	writel_relaxed(readl_relaxed(base + CB_SCTLR) & SCTLR_NSCFG,
		       base + CB_SCTLR);
	writel_relaxed(readl_relaxed(base + CB_FSR), base + CB_FSR);
	writeq_relaxed(context_ttbr0(domain, bank->asid), base + CB_TTBR0);
	writeq_relaxed(0, base + CB_TTBR1);
	writel_relaxed((cfg->arm_lpae_s1_cfg.tcr >> 32) | TTBCR2_SEP_UPSTREAM,
		       base + CB_TTBCR2);
	writel_relaxed(cfg->arm_lpae_s1_cfg.tcr, base + CB_TTBCR);
	writel_relaxed(0, base + CB_CONTEXTIDR);
	writel_relaxed(cfg->arm_lpae_s1_cfg.mair[0], base + CB_MAIR0);
	writel_relaxed(cfg->arm_lpae_s1_cfg.mair[1], base + CB_MAIR1);
}

static int context_attach(struct iommu_domain *iommu_domain, struct device *dev)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	struct qcom_context_smmu *smmu = context_smmu(dev);
	struct iommu_fwspec *spec = dev->iommu_fwspec;
	unsigned int i;
	unsigned long flags;
	int ret = 0, firmware_result = 0;

	if (!smmu || !spec->num_ids)
		return -ENODEV;

	mutex_lock(&smmu->attach_lock);
	if (domain->client) {
		ret = domain->client == dev ? 0 : -EBUSY;
		goto unlock;
	}
	if (domain->pgtbl && domain->config.iommu_dev != smmu->dev) {
		ret = -EINVAL;
		goto unlock;
	}

	for (i = 0; i < spec->num_ids; i++) {
		if (smmu->banks[spec->ids[i]]->domain) {
			ret = -EBUSY;
			goto unlock;
		}
	}

	if (!smmu->active_domains) {
		ret = context_enable_clocks(smmu);
		if (ret)
			goto unlock;
	}

	for (i = 0; i < spec->num_ids; i++) {
		struct qcom_context_bank *bank = smmu->banks[spec->ids[i]];

		if (bank->configured)
			continue;
		ret = scm_restore_sec_cfg(smmu->firmware_id, bank->asid, &firmware_result);
		if (ret || firmware_result) {
			dev_err(smmu->dev, "firmware setup context %u failed: %d/%d\n",
				bank->asid, ret, firmware_result);
			ret = ret ?: -EIO;
			goto disable_clocks;
		}
		bank->configured = true;
	}

	if (!domain->pgtbl) {
		domain->config.pgsize_bitmap = PGSIZES;
		domain->config.ias = 32;
		domain->config.oas = 40;
		domain->config.tlb = &context_tlb_ops;
		domain->config.iommu_dev = smmu->dev;
		domain->pgtbl = alloc_io_pgtable_ops(ARM_32_LPAE_S1,
					     &domain->config, domain);
		if (!domain->pgtbl) {
			ret = -ENOMEM;
			goto disable_clocks;
		}
		iommu_domain->pgsize_bitmap = domain->config.pgsize_bitmap;
		iommu_domain->geometry.aperture_end = U32_MAX;
		iommu_domain->geometry.force_aperture = true;
	}

	spin_lock_irqsave(&domain->lock, flags);
	domain->client = dev;
	for (i = 0; i < spec->num_ids; i++)
		context_program_bank(domain, smmu->banks[spec->ids[i]]);
	context_tlb_flush_all(domain);
	for (i = 0; i < spec->num_ids; i++) {
		struct qcom_context_bank *bank = smmu->banks[spec->ids[i]];
		u64 ttbr;
		u32 sctlr;

		sctlr = readl_relaxed(bank->base + CB_SCTLR) & SCTLR_NSCFG;
		writel(sctlr | SCTLR_ENABLE, bank->base + CB_SCTLR);
		sctlr = readl_relaxed(bank->base + CB_SCTLR);
		ttbr = readq_relaxed(bank->base + CB_TTBR0);
		if (!(sctlr & SCTLR_M) || ttbr != context_ttbr0(domain, bank->asid)) {
			dev_err(smmu->dev,
				"context %u did not enable: sctlr=%08x tcr=%08x ttbr=%016llx\n",
				bank->asid, sctlr,
				readl_relaxed(bank->base + CB_TTBCR), ttbr);
			ret = -EIO;
			break;
		}
		bank->domain = domain;
	}
	if (ret) {
		for (i = 0; i < spec->num_ids; i++) {
			struct qcom_context_bank *bank = smmu->banks[spec->ids[i]];

			writel(readl_relaxed(bank->base + CB_SCTLR) & SCTLR_NSCFG,
			       bank->base + CB_SCTLR);
			bank->configured = false;
			bank->domain = NULL;
		}
		context_tlb_flush_all(domain);
		domain->client = NULL;
	}
	spin_unlock_irqrestore(&domain->lock, flags);
	if (ret)
		goto disable_clocks;
	++smmu->active_domains;
	goto unlock;

disable_clocks:
	if (!smmu->active_domains)
		context_disable_clocks(smmu);
unlock:
	mutex_unlock(&smmu->attach_lock);
	return ret;
}

static void context_detach(struct iommu_domain *iommu_domain, struct device *dev)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	struct qcom_context_smmu *smmu = context_smmu(dev);
	struct iommu_fwspec *spec = dev->iommu_fwspec;
	unsigned long flags;
	unsigned int i;

	mutex_lock(&smmu->attach_lock);
	if (domain->client != dev)
		goto unlock;

	spin_lock_irqsave(&domain->lock, flags);
	for (i = 0; i < spec->num_ids; i++) {
		struct qcom_context_bank *bank = smmu->banks[spec->ids[i]];

		writel(readl_relaxed(bank->base + CB_SCTLR) & SCTLR_NSCFG,
		       bank->base + CB_SCTLR);
		bank->configured = false;
		bank->domain = NULL;
	}
	context_tlb_flush_all(domain);
	domain->client = NULL;
	spin_unlock_irqrestore(&domain->lock, flags);
	if (!--smmu->active_domains)
		context_disable_clocks(smmu);
unlock:
	mutex_unlock(&smmu->attach_lock);
}

static int context_map(struct iommu_domain *iommu_domain, unsigned long iova,
		       phys_addr_t phys, size_t size, int prot)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	unsigned long flags;
	int ret = -ENODEV;

	spin_lock_irqsave(&domain->lock, flags);
	if (domain->pgtbl)
		ret = domain->pgtbl->map(domain->pgtbl, iova, phys, size, prot);
	spin_unlock_irqrestore(&domain->lock, flags);
	return ret;
}

static size_t context_unmap(struct iommu_domain *iommu_domain, unsigned long iova,
			    size_t size)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	unsigned long flags;
	size_t unmapped = 0;

	spin_lock_irqsave(&domain->lock, flags);
	if (domain->pgtbl)
		unmapped = domain->pgtbl->unmap(domain->pgtbl, iova, size);
	spin_unlock_irqrestore(&domain->lock, flags);
	return unmapped;
}

static phys_addr_t context_iova_to_phys(struct iommu_domain *iommu_domain,
				       dma_addr_t iova)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	unsigned long flags;
	phys_addr_t phys = 0;

	spin_lock_irqsave(&domain->lock, flags);
	if (domain->pgtbl)
		phys = domain->pgtbl->iova_to_phys(domain->pgtbl, iova);
	spin_unlock_irqrestore(&domain->lock, flags);
	return phys;
}

static int context_get_attr(struct iommu_domain *iommu_domain,
			    enum iommu_attr attr, void *data)
{
	struct qcom_context_domain *domain = to_context_domain(iommu_domain);
	unsigned int asid;

	if (!domain->client)
		return -ENODEV;

	asid = domain->client->iommu_fwspec->ids[0];
	switch (attr) {
	case DOMAIN_ATTR_CONTEXT_BANK:
		*(unsigned int *)data = asid;
		return 0;
	case DOMAIN_ATTR_TTBR0:
		*(u64 *)data = context_ttbr0(domain, asid);
		return 0;
	case DOMAIN_ATTR_CONTEXTIDR:
		*(u32 *)data = 0;
		return 0;
	default:
		return -ENODEV;
	}
}

static int context_of_xlate(struct device *dev, struct of_phandle_args *args)
{
	struct platform_device *pdev = of_find_device_by_node(args->np);
	struct qcom_context_smmu *smmu;
	u32 asid;

	if (!pdev)
		return -ENODEV;
	smmu = platform_get_drvdata(pdev);
	put_device(&pdev->dev);
	if (!smmu || args->args_count != 1)
		return -EINVAL;

	asid = args->args[0];
	if (asid >= MAX_BANKS || !smmu->banks[asid])
		return -EINVAL;
	if (context_smmu(dev) && context_smmu(dev) != smmu)
		return -EINVAL;

	dev->iommu_fwspec->iommu_priv = smmu;
	return iommu_fwspec_add_ids(dev, &asid, 1);
}

static int context_add_device(struct device *dev)
{
	struct iommu_group *group;

	if (!context_smmu(dev))
		return -ENODEV;

	group = iommu_group_get_for_dev(dev);
	if (IS_ERR(group))
		return PTR_ERR(group);
	iommu_group_put(group);
	return 0;
}

static void context_remove_device(struct device *dev)
{
	if (!context_smmu(dev))
		return;

	iommu_group_remove_device(dev);
	iommu_fwspec_free(dev);
}

static const struct iommu_ops qcom_context_ops = {
	.domain_alloc = context_domain_alloc,
	.domain_free = context_domain_free,
	.attach_dev = context_attach,
	.detach_dev = context_detach,
	.map = context_map,
	.unmap = context_unmap,
	.map_sg = default_iommu_map_sg,
	.iova_to_phys = context_iova_to_phys,
	.domain_get_attr = context_get_attr,
	.of_xlate = context_of_xlate,
	.add_device = context_add_device,
	.remove_device = context_remove_device,
	.device_group = generic_device_group,
	.pgsize_bitmap = PGSIZES,
};

static int context_parse_bank(struct qcom_context_smmu *smmu,
			      struct device_node *node)
{
	struct qcom_context_bank *bank;
	struct resource res;
	u32 offset, asid;
	int irq, ret;

	if (!of_device_is_compatible(node, "qcom,msm-iommu-v1-ns") ||
	    of_property_read_u32(node, "reg", &offset) || offset % CB_STRIDE)
		return -EINVAL;

	asid = offset / CB_STRIDE;
	if (!asid || asid >= MAX_BANKS || smmu->banks[asid])
		return -EINVAL;

	ret = of_address_to_resource(node, 0, &res);
	if (ret || resource_size(&res) != CB_STRIDE)
		return -EINVAL;

	bank = devm_kzalloc(smmu->dev, sizeof(*bank), GFP_KERNEL);
	if (!bank)
		return -ENOMEM;
	bank->base = devm_ioremap_resource(smmu->dev, &res);
	if (IS_ERR(bank->base))
		return PTR_ERR(bank->base);

	irq = of_irq_get(node, 0);
	if (irq <= 0)
		return irq ?: -EINVAL;
	bank->smmu = smmu;
	bank->asid = asid;
	ret = devm_request_threaded_irq(smmu->dev, irq, NULL, context_fault,
					IRQF_ONESHOT | IRQF_SHARED, dev_name(smmu->dev), bank);
	if (ret)
		return ret;

	smmu->banks[asid] = bank;
	return 0;
}

static int context_configure_existing(struct device *dev, void *data)
{
	int ret;

	if (!dev->iommu_fwspec && dev->of_node &&
	    of_iommu_configure(dev, dev->of_node) == &qcom_context_ops) {
		ret = context_add_device(dev);
		if (ret)
			dev_err(dev, "failed to set up context IOMMU group: %d\n", ret);
	}

	return 0;
}

static int qcom_context_probe(struct platform_device *pdev)
{
	static const char * const clock_names[SMMU_CLOCKS] = {
		"iface", "bus", "tbu", "gtcu_iface"
	};
	struct device *dev = &pdev->dev;
	struct device_node *child;
	struct qcom_context_smmu *smmu;
	bool present = iommu_present(&platform_bus_type);
	int i, ret;

	if (present && platform_bus_type.iommu_ops != &qcom_context_ops)
		return -EBUSY;

	smmu = devm_kzalloc(dev, sizeof(*smmu), GFP_KERNEL);
	if (!smmu)
		return -ENOMEM;
	smmu->dev = dev;
	mutex_init(&smmu->attach_lock);
	ret = of_property_read_u32(dev->of_node, "qcom,iommu-secure-id",
				   &smmu->firmware_id);
	if (ret)
		return ret;

	for (i = 0; i < SMMU_CLOCKS; i++) {
		smmu->clocks[i] = devm_clk_get(dev, clock_names[i]);
		if (IS_ERR(smmu->clocks[i])) {
			ret = PTR_ERR(smmu->clocks[i]);
			if (i < 2 || ret != -ENOENT)
				return ret;
			smmu->clocks[i] = NULL;
		}
	}

	for_each_available_child_of_node(dev->of_node, child) {
		ret = context_parse_bank(smmu, child);
		if (ret) {
			of_node_put(child);
			return ret;
		}
	}

	if (!present) {
		ret = bus_set_iommu(&platform_bus_type, &qcom_context_ops);
		if (ret)
			return ret;
	}
	platform_set_drvdata(pdev, smmu);
	of_iommu_set_ops(dev->of_node, &qcom_context_ops);
	bus_for_each_dev(&platform_bus_type, NULL, NULL, context_configure_existing);

	return 0;
}

static const struct of_device_id qcom_context_match[] = {
	{ .compatible = "qcom,msm8909-context-smmu" },
	{ }
};

static struct platform_driver qcom_context_driver = {
	.probe = qcom_context_probe,
	.driver = {
		.name = "qcom-smmu-context",
		.of_match_table = qcom_context_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(qcom_context_driver);
