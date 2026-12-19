#pragma once
#include "sim_snapshot.h"
#include "atomic_types.h"
#include "threads.h"

namespace nslib
{
// When the render thread first starts, each frame needs to have an initial owner
enum render_payload_init_owner_ind
{
    RENDER_PAYLOAD_INIT_OWNER_IND_SIM,
    RENDER_PAYLOAD_INIT_OWNER_IND_PUB,
    RENDER_PAYLOAD_INIT_OWNER_IND_RNDR,
    RENDER_PAYLOAD_COUNT
};

enum render_thread_mode
{
    RENDER_THREAD_MODE_INLINE,    // no thread; runs on the caller. debug / repro.
    RENDER_THREAD_MODE_LOCKSTEP,  // thread; sim blocks until present. step 2.
    RENDER_THREAD_MODE_PIPELINED, // thread; sim runs ahead. step 5.
};

// Runs on the render thread. Touch only m, p, and immutable assets - reaching through user
// to read live sim state works in LOCKSTEP and corrupts in PIPELINED.
using build_manifest_cb = void(rmanifest *m, const sim_snapshot &ss, const platform_snapshot &pf_ss, void *user);
using apply_sim_snapshot_cb = void(renderer *r, const sim_snapshot &ss, void *user);
using apply_platform_snapshot_cb = void(renderer *r, const platform_snapshot &ss, void *user);

constexpr u8 PLATFORM_THREAD_IDX = 0;
constexpr u8 RENDER_THREAD_IDX = 1;

struct render_thread_cfg
{
    renderer *rndr; // already initialized
    render_thread_mode mode;
    sizet sim_snapshot_arena_size;
    sizet platform_snapshot_arena_size;
    s64 fixed_timestep_ns;

    build_manifest_cb *build; // required
    void *build_user;
    apply_sim_snapshot_cb *apply_sim_ss; // required
    void *apply_sim_ss_user;
    apply_platform_snapshot_cb *apply_pf_ss; // required
    void *apply_pf_ss_user;
};

enum render_handoff_state
{
    RENDER_HANDOFF_IDLE,
    RENDER_HANDOFF_SIM_READY,
    RENDER_HANDOFF_RENDER_DONE,
};

template<typename T>
struct rt_triple_buffer
{
    T payloads[RENDER_PAYLOAD_COUNT];

    // Holds exactly one buffer index.
    // Producer swaps completed write buffer into it.
    // Consumer swaps old read buffer into it.
    atomic_u32 pub_idx{RENDER_PAYLOAD_INIT_OWNER_IND_PUB};
    // Sim (platform) owned
    u32 write_idx{RENDER_PAYLOAD_INIT_OWNER_IND_SIM};
    // Render thread owned except in inline mode
    u32 read_idx{RENDER_PAYLOAD_INIT_OWNER_IND_RNDR};
};

struct render_thread
{
    // Immutable after init_render_thread - readable from either thread with no lock.
    render_thread_cfg cfg{};

    // Unused when cfg.mode == RENDER_THREAD_MODE_INLINE.
    thread thrd{};

    // Shutdown flag
    atomic_b8 shutdown{false};

    // Sim snapshots shared by render/sim
    rt_triple_buffer<sim_snapshot> sim_ss{};

    // Platform snapshots shared by render/sim
    rt_triple_buffer<platform_snapshot> pf_ss{};

    // Set each time we submit a snapshot to the render thread with the snapshot's step count
    u32 published_step{0};

    // When we get a new snapshot, if the write bit is not set, we set the confirmed step to the published step (we do
    // this before setting the published step to the snapshot's step count) to indicate that we know the render thread
    // processed that step.
    u32 confirmed_step{0};
};

// Spawns the thread (unless mode == INLINE). Asserts cfg.build != nullptr.
// Call AFTER init_renderer and after all blueprints are authored + compiled.
bool init_render_thread(render_thread *rt, mem_arena *upstream, const render_thread_cfg &cfg);

// Signals shutdown, joins, then tears down the sync primitives. Must be called before
// terminate_renderer - the render thread touches the renderer right up until it joins.
void terminate_render_thread(render_thread *rt);

// Must be called from the platform thread.
sim_snapshot *get_sim_write_slot(render_thread *rt);

// Must be called from the platform thread.
platform_snapshot *get_platform_write_slot(render_thread *rt);

// Call this from platform thread before building the snapshot to update the the confirmed step, if we can
void update_confirmed_sim_step(render_thread *rt);

// Must be called from the window-owning (platform) thread after building the snapshot. Returns false when the frame
// asked the app to stop. Under PIPELINED this reports the PREVIOUS frame's result.
void submit_sim_step(render_thread *rt);

bool submit_platform_frame(render_thread *rt);

} // namespace nslib
