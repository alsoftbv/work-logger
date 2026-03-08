# Ubicloud Interview Prep Guide

## 1. What is Ubicloud?

Ubicloud is an **open source alternative to AWS** — think "Linux for cloud providers." It provides IaaS (Infrastructure-as-a-Service) capabilities on **bare metal servers** from providers like Hetzner, Leaseweb, and AWS Bare Metal.

**Key value proposition:** Their managed cloud is **~3x cheaper than AWS**, and egress traffic costs **30x less** than competing clouds.

**Tagline:** "An open source cloud that can run anywhere."

### Company Background
- **Founded by:** Ozgun Erdogan, Umur Cubukcu, and Daniel Farina
- **Background:** The founders previously co-founded **Citus Data** (distributed PostgreSQL), acquired by **Microsoft in 2019**. Team members have backgrounds at Azure, Amazon, and Heroku
- **Funding:** $16M seed round, backed by Y Combinator and 500 Emerging Europe
- **Customers:** 500+ customers on their managed cloud
- **License:** AGPL-3.0

---

## 2. Architecture Overview

Ubicloud follows a **control plane / data plane** model:

```
┌─────────────────────────────────────────────────┐
│                 CONTROL PLANE                    │
│  (Ruby app, PostgreSQL, manages all resources)   │
│                                                  │
│  Roda (HTTP) ─► Sequel (ORM) ─► PostgreSQL       │
│  Rodauth (Auth)                                  │
│  Prog classes (workflow orchestration)           │
│  Semaphores (resource coordination)              │
└───────────────┬─────────────────────────────────┘
                │ SSH (not REST!)
                ▼
┌─────────────────────────────────────────────────┐
│                  DATA PLANE                      │
│  (Bare metal Linux servers running workloads)    │
│                                                  │
│  Cloud Hypervisor (VMs) + Linux Namespaces       │
│  SPDK (block storage) + bdev layers             │
│  IPsec (encrypted networking)                    │
│  nftables (firewalls, load balancers)            │
└─────────────────────────────────────────────────┘
```

**Critical design choice:** The control plane communicates with the data plane via **SSH** (using `net-ssh`), not REST APIs. This is unusual and worth discussing.

---

## 3. Technology Stack

| Layer | Technology | Why it matters |
|-------|-----------|---------------|
| **Language** | Ruby | Unconventional for infra; proves Ruby works for control planes |
| **Web Framework** | Roda | Lightweight, fast Ruby web framework |
| **ORM** | Sequel | Flexible, supports complex queries |
| **Auth** | Rodauth | Mature, security-focused (MFA, WebAuthn) |
| **Database** | PostgreSQL | All control plane state stored here |
| **Hypervisor** | Cloud Hypervisor | Lightweight, security-focused VMM |
| **Storage** | SPDK | User-mode storage for high performance |
| **Networking** | IPsec + nftables | Encrypted VPN + firewalls |
| **Frontend** | Tailwind CSS, jQuery | Server-side rendering via Roda |
| **Testing** | RSpec | Standard Ruby testing |
| **Containers** | Docker | For control plane deployment |

**Fun fact:** Jeremy Evans maintains Roda, Sequel, AND Rodauth — so they all work seamlessly together.

---

## 4. Core Services

| Service | Description |
|---------|-------------|
| **Elastic Compute** | VMs via Cloud Hypervisor, isolated in Linux namespaces |
| **Block Storage** | Non-replicated, SPDK-based, encrypted at rest |
| **Networking** | IPsec encryption, IPv4/IPv6 dual-stack, private VNets |
| **Firewall** | nftables-based, per-VM rules |
| **Load Balancer** | nftables-based traffic distribution |
| **Managed Postgres** | Hosted PostgreSQL service |
| **Kubernetes (K8s)** | Managed container orchestration |
| **GitHub Actions Runners** | CI/CD runner hosting |
| **AI Inference** | GPU-based inference infrastructure |
| **IAM** | Attribute-Based Access Control (ABAC) |

---

## 5. Key Technical Deep Dives

### 5a. Control Plane Architecture (Prog/Semaphore Pattern)

Ubicloud uses a custom **workflow orchestration system** built on two core concepts:

- **`Prog` classes** — Workflow programs that manage the lifecycle of cloud resources. They can "bud" (spawn child workflows), "reap" (collect results), push/pop frames onto a stack, and "nap" (wait/sleep). Think of them as state machines for resource provisioning.

- **`Semaphores`** — Coordination primitives for managing concurrent access to resources. Increment/decrement to control parallel operations.

- **`ResourceMethods`** — Common patterns for CRUD operations on cloud resources.

This is basically their own lightweight orchestration framework — no Kubernetes or external workflow engines needed.

### 5b. Virtualization

- Uses **Cloud Hypervisor** (not QEMU/KVM directly, not Firecracker)
- Each VM runs inside a **Linux namespace** for extra isolation
- **Tap devices** for networking, encapsulated in network namespaces
- Similar model to Firecracker but with different trade-offs

### 5c. Block Storage (SPDK)

SPDK (Storage Performance Development Kit) runs in **user space** (not kernel), enabling fast iteration:

```
┌──────────────┐
│  bdev_crypt   │  ← Encryption layer
├──────────────┤
│  bdev_aio     │  ← Async I/O layer
├──────────────┤
│  NVMe/Files   │  ← Physical storage
└──────────────┘
```

**Key optimization:** They switched from ext4 to **btrfs** for copy-on-write support. Using `cp --reflink=auto`, VM image copies complete in **< 1 second** instead of minutes. This was critical for GitHub Actions runners that need 15-30 second start times.

They also built **`bdev_ubi`** — a custom SPDK bdev that provides **copy-on-access** for base images, eliminating initial copy delays entirely.

### 5d. Networking

- **IPsec** for encrypted tunnels between hosts
- **nftables** for firewalls (similar to Red Hat's approach)
- **Dual-stack** IPv4 + IPv6
- Each customer VM isolated in a separate **network namespace**

---

## 6. Deployment Models

### Managed Platform (console.ubicloud.com)
- Sign up, start using in 2 minutes
- Ubicloud handles orchestration, security, convenience
- Runs on top of bare metal providers

### Self-Hosted ("Build Your Own Cloud")
- Run the control plane yourself
- Connect bare metal servers via "cloudification" script
- Full control and portability

---

## 7. How Ubicloud Differs from OpenStack

This is a **critical interview topic** — they explicitly position against OpenStack:

| Aspect | OpenStack | Ubicloud |
|--------|-----------|----------|
| **Philosophy** | Support everything (10 hypervisors, 10 S3 implementations) | Opinionated, pick one good option |
| **Complexity** | Needs "an army of people" to operate | Managed service available day one |
| **Era** | 2010s architecture | Modern, cloud-native design |
| **Managed offering** | No managed OpenStack-as-a-service | Managed service from day one |
| **Setup time** | Weeks/months | 2 minutes |

**Key quote from founder Umur Cubukcu:** "OpenStack is from a different era... in order to make it work, you really need an army of people."

---

## 8. The "10% Strategy"

Ubicloud aims to implement the **10% of cloud services that power 80% of workloads**. They won't replicate all 200+ AWS services — just the essential ones (compute, storage, networking, databases, CI/CD).

This is similar to the **Pareto principle** applied to cloud services.

---

## 9. Likely Interview Questions & Talking Points

### Technical Questions

**Q: Why Ruby for cloud infrastructure?**
A: Ruby + Roda + Sequel provides a productive, readable codebase for control plane logic. The control plane is fundamentally an HTTP app with a database — Ruby excels at this. The data plane uses C/C++ tools (Cloud Hypervisor, SPDK) where performance matters.

**Q: How does Ubicloud achieve VM isolation?**
A: Multiple layers — Cloud Hypervisor for hardware virtualization, Linux namespaces for process isolation, separate network namespaces per customer, IPsec for network encryption, and encrypted block storage.

**Q: How does the control plane communicate with servers?**
A: Via SSH (using net-ssh Ruby gem), not REST APIs. This simplifies the data plane — no agent/daemon needed on servers.

**Q: How do you handle fast VM provisioning?**
A: Btrfs copy-on-write with reflinks for near-instant image copies, plus custom `bdev_ubi` SPDK module for copy-on-access base images. This gets GitHub Actions runners starting in 15-30 seconds.

**Q: What's the storage architecture?**
A: SPDK in user space with layered bdevs — async I/O at the bottom, encryption on top. Non-replicated (single-node) for now, with replication planned.

### Architecture & Design Questions

**Q: Why not use Kubernetes for orchestration?**
A: They built their own Prog/Semaphore system in Ruby. Lighter weight, fits their needs, avoids the complexity of K8s for internal orchestration.

**Q: How does Ubicloud compare to AWS?**
A: 3x cheaper for compute, 30x cheaper for egress. Open source (AGPL). Runs on bare metal from any provider. Covers the essential 10% of services.

**Q: How does multi-tenancy work?**
A: Built-in from day one — encryption at rest and in transit, virtual networking, secrets rotation, network namespace isolation per VM, ABAC for access control.

### Culture & Process Questions

**Q: What's the engineering culture like?**
A: Growth mindset emphasized. AI tools used increasingly in development. Small team (seed stage), high ownership. "Hire for the slope, not the y-intercept."

**Q: What's the interview process?**
A: Standard technical interviews, possibly including an AI-assisted project session (compensated, optional, at the end).

---

## 10. Things to Study Before the Interview

- [ ] Clone and explore the [Ubicloud repo](https://github.com/ubicloud/ubicloud) — look at `loader.rb`, `prog/` directory, `model/` directory
- [ ] Read the `DEVELOPERS.md` file for setup instructions
- [ ] Understand Cloud Hypervisor basics vs QEMU vs Firecracker
- [ ] Review SPDK concepts (bdevs, user-space storage)
- [ ] Know IPsec fundamentals
- [ ] Understand Linux namespaces and network namespaces
- [ ] Be familiar with Roda/Sequel if you haven't used them
- [ ] Understand ABAC (Attribute-Based Access Control) vs RBAC
- [ ] Know the basics of btrfs and copy-on-write
- [ ] If relevant: managed Postgres architecture, distributed inference (DeepSeek, Kimi architectures)

---

## 11. Smart Questions to Ask Them

1. "How has the Prog/Semaphore orchestration pattern scaled as you've added more services? Any plans to evolve it?"
2. "What's the roadmap for replicated block storage?"
3. "How do you handle control plane high availability and disaster recovery?"
4. "What's your approach to Kubernetes — how does your managed K8s differ architecturally from EKS/GKE?"
5. "How do you think about the balance between the managed offering and self-hosted installations?"
6. "What does the on-call and incident response look like at this stage?"
7. "How are you approaching GPU/AI inference workload isolation and scheduling?"

---

## Sources

- [Ubicloud GitHub Repository](https://github.com/ubicloud/ubicloud)
- [Ubicloud Official Site](https://www.ubicloud.com/)
- [TechCrunch: Ubicloud wants to build an open source alternative to AWS](https://techcrunch.com/2024/03/05/ubicloud-wants-to-build-an-open-source-alternative-to-aws/)
- [Ubicloud YC Job Posting](https://www.ycombinator.com/companies/ubicloud/jobs/j4bntEJ-software-engineer)
- [MarkTechPost: Meet Ubicloud](https://www.marktechpost.com/2024/03/22/meet-ubicloud-an-open-source-alternative-to-aws/)
- [DataCenterDynamics: Ubicloud plans open source cloud](https://www.datacenterdynamics.com/en/news/ubicloud-plans-open-source-cloud-platform-by-combining-bare-metal-services/)
