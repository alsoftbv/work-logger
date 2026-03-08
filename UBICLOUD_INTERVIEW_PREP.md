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
┌──────────────────────────────────────────────────────┐
│                   CONTROL PLANE                       │
│  (Ruby monolith — internal codename: "Clover")        │
│                                                       │
│  Roda (HTTP) ─► Sequel (ORM) ─► PostgreSQL 17         │
│  Rodauth (Auth) + OmniAuth (GitHub/Google)            │
│  Strand state machines (persistent in PostgreSQL)     │
│  ~101 Prog classes (workflow orchestration)            │
│  Semaphores (resource coordination)                   │
│  "Respirate" scheduler (thread pool + apoptosis)      │
│  Stripe billing, PagerDuty alerting                   │
└───────────────┬──────────────────────────────────────┘
                │ SSH via net-ssh (not REST!)
                ▼
┌──────────────────────────────────────────────────────┐
│               DATA PLANE ("Rhizome")                  │
│  (Ruby code deployed onto bare metal hosts)           │
│                                                       │
│  rhizome/host/          — VM host management          │
│  rhizome/postgres/      — Managed Postgres            │
│  rhizome/kubernetes/    — Managed K8s (Go)            │
│  rhizome/minio/         — Object storage              │
│  rhizome/inference_endpoint/ — AI inference           │
│                                                       │
│  Cloud Hypervisor (VMs) + Linux Namespaces            │
│  SPDK (block storage) + bdev layers                   │
│  IPsec (encrypted networking)                         │
│  nftables (firewalls, load balancers)                 │
│  1GB Hugepages for VM memory                          │
└──────────────────────────────────────────────────────┘
```

**"Rhizome"** (botanical: horizontal root system) — each service has its own subdirectory with separate Gemfile, tests, and bin scripts. The control plane bootstraps rhizome onto hosts via `Prog::BootstrapRhizome`.

**Critical design choice:** The control plane communicates with the data plane via **SSH** (using `net-ssh`), not REST APIs. No agent/daemon needed on servers — simpler but requires careful SSH connection management.

---

## 3. Technology Stack

| Layer | Technology | Why it matters |
|-------|-----------|---------------|
| **Language** | Ruby 3.4 | Unconventional for infra; proves Ruby works for control planes |
| **Web Framework** | Roda | Lightweight, fast Ruby web framework |
| **ORM** | Sequel | Faster than ActiveRecord, excellent prepared statements |
| **Auth** | Rodauth + OmniAuth | MFA, WebAuthn, GitHub/Google OAuth2 |
| **CLI** | Rodish | CLI framework (also by Jeremy Evans) |
| **Database** | PostgreSQL 17 | All control plane state + strand state machines |
| **Web Server** | Puma | Multi-threaded Ruby web server |
| **Hypervisor** | Cloud Hypervisor | Rust-based VMM, smaller attack surface than QEMU |
| **Storage** | SPDK | User-mode storage for high performance |
| **Networking** | IPsec + nftables | Encrypted VPN + firewalls |
| **Frontend** | Tailwind CSS, jQuery | Server-side rendering via Roda |
| **Testing** | RSpec + WebMock + Capybara | ~429 spec files |
| **Linting** | RuboCop + Brakeman | Standard + security scanning |
| **Containers** | Docker | For control plane deployment |
| **Also** | Go 1.24 | Used for Kubernetes components only |

**Fun fact:** Jeremy Evans maintains Roda, Sequel, AND Rodauth — so they all work seamlessly together.

---

## 4. Core Services

| Service | Description |
|---------|-------------|
| **Elastic Compute** | VMs via Cloud Hypervisor, multiple families (standard, burstable, premium, GPU), x64 + arm64 |
| **Block Storage** | Non-replicated, SPDK-based, AES-256-GCM encrypted at rest, per-disk I/O limits |
| **Networking** | IPsec encryption, IPv4/IPv6 dual-stack, private subnets |
| **Firewall** | nftables-based, per-subnet or per-VM rules |
| **Load Balancer** | nftables-based, auto TLS via ACME/ZeroSSL |
| **Managed Postgres** | Full managed service, ParadeDB + Lantern extensions, backup timelines |
| **Kubernetes (K8s)** | K8s v1.32-v1.34, etcd backups, nodepools |
| **GitHub Actions Runners** | Deep GitHub App integration, MinIO-backed caching, AWS spot spillover |
| **AI Inference** | GPU passthrough (IOMMU), GPU partitioning, RunPod + HuggingFace integration |
| **Object Storage** | MinIO clusters (S3-compatible) |
| **Monitoring** | VictoriaMetrics + Grafana dashboards |
| **IAM** | ABAC with projects, tags, OIDC providers, API keys |

---

## 5. Key Technical Deep Dives

### 5a. The "Strand" State Machine (Most Important Concept!)

This is Ubicloud's most distinctive architectural pattern. A **Strand** (`model/strand.rb`) is a **persistent state machine stored in PostgreSQL**:

```
┌─────────────────────────────────────────────┐
│  Strand (one row in PostgreSQL)             │
│                                             │
│  prog:  "Vm::Nexus"    (which program)      │
│  label: "start"        (current state)      │
│  stack: [...]          (JSONB data)         │
│  lease: <timestamp>    (who owns it)        │
└─────────────────────────────────────────────┘
```

**Flow control uses Ruby exceptions:**
- **`Hop`** — transition to a new state
- **`Nap`** — sleep and retry later
- **`Pop`** — return to parent strand
- **`Exit`** — complete the strand
- **`Bud`** — spawn a child strand

**Distributed concurrency:** Strands are leased via `SELECT ... FOR NO KEY UPDATE SKIP LOCKED`. Leases auto-expire after 120 seconds for fault tolerance. Exponential backoff on retries.

**Why this matters:** No external workflow engine needed (no Temporal, no Airflow, no message queues). All state lives in PostgreSQL with full ACID guarantees. You can debug running workflows with plain SQL.

### 5a-ii. The "Respirate" Scheduler

The background process `bin/respirate` runs `Scheduling::Dispatcher`:
- Thread pool (default 8 threads) scans for runnable strands
- Uses `SizedQueue` for backpressure
- **"Apoptosis" pattern:** Each strand thread has a paired watchdog — if a strand runs >91 seconds, the **entire process self-terminates** (like biological cell death) to prevent resource leaks
- Supports partitioned mode for horizontal scaling across multiple respirate processes
- Emits p50/p75/p95/p99 metrics every 200 strand runs

### 5a-iii. Prog Classes & Semaphores

- **`Prog` classes** (~101 in the codebase) — Each manages the lifecycle of one resource type (e.g., `Prog::Vm::Nexus` for VMs, `Prog::Postgres::PostgresResourceNexus` for managed Postgres). They define state transitions using `hop`, `nap`, `pop`, `bud`.

- **`Semaphores`** — Coordination primitives for controlling concurrent access to resources (increment/decrement).

- **`ResourceMethods`** — Common CRUD patterns for cloud resources.

### 5a-iv. UBID — Custom ID System

Ubicloud uses **UBID** (Ubicloud Unique ID) — a UUIDv8-compatible format that encodes:
- A **type prefix** (2 chars, base32) — e.g., "vm" for VMs, "pg" for Postgres
- A timestamp
- Parity bits

You can look at any UBID and immediately know what resource type it is.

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

### 5e. VM Lifecycle Example (How It All Fits Together)

This is great for showing you understand the system end-to-end:

```
1. User requests VM via console/API
   └─► Roda route (routes/project/vm.rb)
       └─► Prog::Vm::Nexus.assemble()
           ├─ Validates project, location, size, storage
           ├─ Creates VM record + NIC + private subnet
           └─ Creates Strand: prog="Vm::Nexus", label="start"

2. Respirate scheduler picks up the strand
   └─► Runs Prog::Vm::Nexus through states:
       start → allocate_host → prepare_host → bootstrap_rhizome
       → setup_storage (SPDK) → configure_networking (IPsec)
       → start Cloud Hypervisor → wait

3. Host allocation (Scheduling::Allocator) scores candidates by:
   ├─ CPU/memory/storage availability
   ├─ Target utilization (72% standard, 85% premium)
   ├─ Location preference, GPU availability
   ├─ Random jitter for load distribution
   └─ VmHostSlice reuse for burstable VMs
```

### 5f. Engineering Culture Signals

- **Commit messages:** Follow Linux kernel style. Commit messages (not code comments) are the primary way to record design intent (`COMMIT_MESSAGES.md`)
- **No Rails:** Deliberate choice — lighter footprint, faster boot, better SQL control
- **Codebase size:** ~1,286 Ruby files, ~110 models, ~101 progs, ~330 migrations, ~429 spec files
- **"Cloudification":** `Prog::Vm::HostNexus` auto-discovers host topology (CPU, memory, storage, network, PCI devices) via `Prog::LearnCpu`, `LearnMemory`, `LearnStorage`, etc.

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

**Q: Why not use Temporal/Airflow/K8s for orchestration?**
A: The Strand pattern stores all state in PostgreSQL — zero infra dependencies beyond Postgres, full ACID guarantees, debuggable with plain SQL. No message queues, no external workflow engines. The apoptosis pattern handles stuck strands elegantly.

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

- [ ] Clone and explore the [Ubicloud repo](https://github.com/ubicloud/ubicloud)
- [ ] **Priority files to read:** `model/strand.rb`, `prog/base.rb`, `scheduling/dispatcher.rb`, `scheduling/allocator.rb`, `prog/vm/nexus.rb`, `ubid.rb`, `config.rb`
- [ ] Read `DEVELOPERS.md` (internal codename "Clover") and `COMMIT_MESSAGES.md`
- [ ] Understand Cloud Hypervisor basics vs QEMU vs Firecracker
- [ ] Review SPDK concepts (bdevs, user-space storage)
- [ ] Know IPsec fundamentals
- [ ] Understand Linux namespaces and network namespaces
- [ ] Be familiar with Roda/Sequel if you haven't used them
- [ ] Understand ABAC (Attribute-Based Access Control) vs RBAC
- [ ] Know the basics of btrfs and copy-on-write
- [ ] If relevant: managed Postgres architecture, distributed inference (DeepSeek, Kimi architectures)
- [ ] Understand `SELECT ... FOR NO KEY UPDATE SKIP LOCKED` (PostgreSQL advisory locking pattern)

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
