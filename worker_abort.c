// Use the pinned runtime's Win64 virtual unwind and native EH site stack.
#include "vendor/Recomp-Framework/runtime/cxxeh.c"

static __thread uint64_t worker_frame;
static __thread jmp_buf worker_site;

jmp_buf *house_worker_site(uint64_t frame) {
    worker_frame = frame;
    return &worker_site;
}

typedef struct {
    uint64_t function, object;
    int nargs;
} Cleanup;

// FH4 cleanup actions for the pinned GameAssembly's managed worker wait.
// Match return PCs (including tail calls), not just functions: the same
// function can throw before a guard is constructed or after it is released.
// Reject other protected regions before running *any* cleanup.
static int worker_actions(Cleanup *actions, int *count, uint64_t beg,
                          uint64_t pc, uint64_t frame, uint64_t ui) {
    switch (beg) {
    case 0x1643d7a50:
        if (pc == 0x1643d7a8f) return 1; // before wait guard construction
        if (pc != 0x1643d7b34 && pc != 0x1643d7c70 && pc != 0x1643d7ce5) return 0;
        // State 2: catch(...) at 0x16443b120 releases an optional wait
        // registration then rethrows. State 4 -> 0 destroys the wait guard.
        if (rd8(frame + 0x70))
            actions[(*count)++] = (Cleanup){0x16403b6a0, rd64(frame + 0x60), 2};
        actions[(*count)++] = (Cleanup){0x164345130, frame + 0x78, 1};
        return 1;
    case 0x16439ca10:
        if (pc != 0x16439ca65) return 0;
        actions[(*count)++] = (Cleanup){0x16439bec0, frame + 0x20, 1};
        return 1;
    case 0x165c6f6c0:
        if (pc != 0x165c6f830) return 0;
        actions[(*count)++] = (Cleanup){0x1642886c0, frame + 0x48, 1};
        return 1;
    case 0x165c5d1f0:
        if (pc == 0x165c5d3a9) return 1; // delegate call in state -1
        if (pc < 0x165c5d304 || pc >= 0x165c5d33c) return 0;
        actions[(*count)++] = (Cleanup){0x164003f70, frame + 0x30, 1};
        return 1;
    case 0x165c483e0:
        if (pc != 0x165c485d5) return 0;
        actions[(*count)++] = (Cleanup){0x164047b50, frame + 0x28, 1};
        return 1;
    case 0x164384890: // catch(Il2CppExceptionWrapper), no unwind action
        return pc == 0x1643848e9;
    default:
        return !(rd8(ui) & 24); // no exception or termination handler
    }
}

void house_worker_abort(CPU *c) {
    if (!worker_frame) return;
    Ctx x;
    memcpy(x.gpr, &c->rax, sizeof x.gpr);
    memcpy(x.xmm, c->xmm, sizeof x.xmm);
    x.pc = rd64(x.gpr[4]);
    x.gpr[4] += 8;
    Cleanup actions[64];
    int count = 0;
    while (x.gpr[4] <= worker_frame && count <= 62) {
        uint64_t base = module_base(x.pc), beg, end, ui;
        if (base != 0x164000000) return;
        if (!find_rf(base, x.pc - 1, &beg, &end, &ui)) {
            x.pc = rd64(x.gpr[4]);
            x.gpr[4] += 8;
            continue;
        }
        uint64_t frame = establisher(&x, ui);
        if (x.pc == 0x16439c6c3 && frame == worker_frame) {
            for (int i = 0; i < count; ++i) {
                uint64_t args[] = {actions[i].object, 0};
                guest_call(c, actions[i].function, actions[i].nargs, args);
            }
            uint64_t args[] = {0, frame};
            guest_call(c, 0x16443a940, 2, args); // original typed catch
            while (t_nsites && t_sites[t_nsites - 1].rsp <= frame) --t_nsites;
            memcpy(&c->rax, x.gpr, sizeof x.gpr);
            memcpy(c->xmm, x.xmm, sizeof x.xmm);
            c->fn = beg;
            worker_frame = 0;
            rt_log("[il2cpp] worker abort caught; resuming detach\n");
            _longjmp(worker_site, 1);
        }
        if (!worker_actions(actions, &count, beg, x.pc, frame, primary_ui(base, ui))) {
            rt_log("[il2cpp] unrecognized worker abort frame %llx at %llx\n",
                   (unsigned long long)beg, (unsigned long long)x.pc);
            return;
        }
        if (!vunwind(base, beg, ui, &x)) return;
    }
}
