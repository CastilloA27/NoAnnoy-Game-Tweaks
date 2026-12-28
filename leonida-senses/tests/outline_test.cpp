// Runs the outline shader on this machine's GPU over a made-up scene: a ball on a floor before a wall, a pole before it.
#include <vulkan/vulkan.h>

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "outline_gpu.h"

namespace {
constexpr uint32_t W = 1968, H = 1104;
VkPhysicalDevice gpu;
VkDevice device;
uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(gpu, &m);
    for (uint32_t i = 0; i < m.memoryTypeCount; ++i)
        if (bits >> i & 1 && (m.memoryTypes[i].propertyFlags & want) == want) return i;
    assert(!"memory");
    return 0;
}
VkImage image(VkFormat f, VkImageUsageFlags use) {
    VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0, VK_IMAGE_TYPE_2D, f, {W, H, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, use, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
    VkImage i;
    assert(!vkCreateImage(device, &c, nullptr, &i));
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(device, i, &r);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VkDeviceMemory m;
    assert(!vkAllocateMemory(device, &a, nullptr, &m) && !vkBindImageMemory(device, i, m, 0));
    return i;
}
struct Buffer { VkBuffer b; void* at; };
Buffer buffer(size_t n) {
    VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
    Buffer o;
    assert(!vkCreateBuffer(device, &c, nullptr, &o.b));
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(device, o.b, &r);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory m;
    assert(!vkAllocateMemory(device, &a, nullptr, &m) && !vkBindBufferMemory(device, o.b, m, 0) && !vkMapMemory(device, m, 0, n, 0, &o.at));
    return o;
}
uint16_t half(float f) { uint32_t u; std::memcpy(&u, &f, 4); return f <= 0 ? 0 : uint16_t(((u >> 23) - 112) << 10 | (u >> 13 & 0x3FF)); }
float whole(uint16_t h) { if (!(h & 0x7C00)) return 0; uint32_t u = ((h >> 10 & 31) + 112) << 23 | uint32_t(h & 0x3FF) << 13; float f; std::memcpy(&f, &u, 4); return f; }
float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
enum What : uint8_t { kNothing, kFloor, kWall, kBall, kPole };
}  // namespace

int main(int argc, char** argv) {
    const VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "outline_test", 1, nullptr, 0, VK_API_VERSION_1_2};
    const VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &app, 0, nullptr, 0, nullptr};
    VkInstance instance;
    uint32_t n = 1;
    if (vkCreateInstance(&ic, nullptr, &instance) || vkEnumeratePhysicalDevices(instance, &n, &gpu) < 0 || !n) {
        std::puts("outline_test: skipped, no Vulkan device here");
        return 0;
    }
    const float one = 1;
    const VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, 0, 1, &one};
    const VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, nullptr, 0, 1, &qc, 0, nullptr, 0, nullptr, nullptr};
    assert(!vkCreateDevice(gpu, &dc, nullptr, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, 0, 0, &queue);

    // The camera looks along +y, slightly down and turned; numbers as the title's.
    const float yaw = .3f, pitch = -.2f;
    outline::View v{};
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float right[3] = {cy, sy, 0}, back[3] = {sy * cp, -cy * cp, -sp}, up[3] = {-sy * sp, cy * sp, cp};
    const float upFixed[3] = {right[1] * -back[2] - right[2] * -back[1], right[2] * -back[0] - right[0] * -back[2], right[0] * -back[1] - right[1] * -back[0]};
    (void)up;
    std::memcpy(v.axes[0], right, 12), std::memcpy(v.axes[1], upFixed, 12), std::memcpy(v.axes[2], back, 12);
    v.at[0] = -968, v.at[1] = 1584, v.at[2] = 6;
    v.sx = 1.2188f, v.sy = 2.1667f, v.jx = -.0005f, v.jy = -.0003f, v.near = .05f;
    float fwd[3] = {-back[0], -back[1], -back[2]};
    const float ball[3] = {v.at[0] + fwd[0] * 5, v.at[1] + fwd[1] * 5, 5.0f};
    const float radius = .4f, ground = ball[2] - radius;
    const float pole[2] = {v.at[0] + fwd[0] * 3 + right[0] * .1f, v.at[1] + fwd[1] * 3 + right[1] * .1f};

    const char* mode = argc > 2 ? argv[2] : "";
    const bool sweep = !std::strcmp(mode, "sweep"), gun = !std::strcmp(mode, "gun"), bag = !std::strcmp(mode, "bag"), body = !std::strcmp(mode, "body");  // a picture of the sweep; a gun on the floor; a bag on its side; the ball as an animal's shape
    // The gun: its body, and a barrel and a magazine that stick out of it, thinner. It lies flat, in place of the ball.
    const float turn = .7f, axis[3][3] = {{std::cos(turn), std::sin(turn), 0}, {-std::sin(turn), std::cos(turn), 0}, {0, 0, 1}};
    const float gunAt[3] = {v.at[0] + fwd[0] * 2.5f, v.at[1] + fwd[1] * 2.5f, ground + .028f};
    const float parts[3][2][3] = {{{-.3f, -.06f, -.025f}, {.3f, .06f, .025f}}, {{.3f, .02f, -.012f}, {.4f, .05f, .012f}}, {{-.05f, -.13f, -.013f}, {.02f, -.06f, .013f}}};

    std::vector<What> what(W * H, kNothing);
    std::vector<float> depth(W * H, 0);
    std::vector<uint16_t> colour(W * H * 4);
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) {
            const float nx = (x + .5f) / W * 2 - 1, ny = 1 - (y + .5f) / H * 2;
            const float vx = (nx + v.jx) / v.sx, vy = (ny + v.jy) / v.sy;  // at one metre of view depth
            float r[3];
            for (int k = 0; k < 3; ++k) r[k] = right[k] * vx + upFixed[k] * vy + fwd[k];
            float best = 1e9f;
            What w = kNothing;
            const auto hit = [&](float t, What k) { if (t > .1f && t < best) best = t, w = k; };
            if (r[2] < 0) hit((ground - v.at[2]) / r[2], kFloor);
            hit((v.at[1] + 9 - v.at[1]) / r[1], kWall);
            const float o[3] = {v.at[0] - ball[0], v.at[1] - ball[1], v.at[2] - ball[2]};
            const float a = dot(r, r), b = dot(o, r), c = dot(o, o) - radius * radius, q = b * b - a * c;
            if (q > 0 && !gun) hit((-b - std::sqrt(q)) / a, kBall);
            for (const auto& part : parts) {
                float in = 0, away = 1e9f;
                for (int k = 0; gun && k < 3; ++k) {
                    const float rel[3] = {v.at[0] - gunAt[0], v.at[1] - gunAt[1], v.at[2] - gunAt[2]};
                    const float from = dot(axis[k], rel), by = dot(axis[k], r), t0 = (part[0][k] - from) / by, t1 = (part[1][k] - from) / by;
                    in = std::fmax(in, std::fmin(t0, t1)), away = std::fmin(away, std::fmax(t0, t1));
                }
                if (gun && in < away) hit(in, kBall);
            }
            const float po[2] = {v.at[0] - pole[0], v.at[1] - pole[1]};
            const float pa = r[0] * r[0] + r[1] * r[1], pb = po[0] * r[0] + po[1] * r[1], pc = po[0] * po[0] + po[1] * po[1] - .0025f, pq = pb * pb - pa * pc;
            if (pq > 0) hit((-pb - std::sqrt(pq)) / pa, kPole);
            what[y * W + x] = w;
            depth[y * W + x] = w ? v.near / best : 0;
            const float grey[5] = {60, 14, 26, 9, 4};
            for (int k = 0; k < 3; ++k) colour[(y * W + x) * 4 + size_t(k)] = half(grey[w]);
            colour[(y * W + x) * 4 + 3] = half(1);
        }

    const VkImage scene = image(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const VkImage deep = image(VK_FORMAT_D32_SFLOAT_S8_UINT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const Buffer in = buffer(W * H * 8), zs = buffer(W * H * 4), out = buffer(W * H * 8);
    std::memcpy(in.at, colour.data(), W * H * 8);
    std::memcpy(zs.at, depth.data(), W * H * 4);
    const VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0};
    VkCommandPool pool;
    assert(!vkCreateCommandPool(device, &pc, nullptr, &pool));
    const VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cmd;
    assert(!vkAllocateCommandBuffers(device, &ca, &cmd));

    outline::Thing t{};
    std::memcpy(t.axes, axis, sizeof axis);
    std::memcpy(t.at, gun ? gunAt : ball, 12);
    for (int k = 0; k < 3; ++k) t.lo[k] = -radius * 1.01f, t.hi[k] = radius * 1.01f, t.colour[k] = 1;
    t.strength = 1;
    t.flags = outline::kOutline;
    for (int k = 0; gun && k < 3; ++k) t.lo[k] = parts[0][0][k] * 1.01f, t.hi[k] = parts[0][1][k] * 1.01f;
    if (gun) t.grow[0] = .15f, t.grow[1] = .09f;  // only the body's box is known
    t.up[2] = 1, t.floor = gun ? -.028f + .005f : -radius + .02f;
    if (bag) {  // its own x points up, a little askew; its box is far larger than it is
        const float lean = .05f, axes[3][3] = {{std::sin(lean), 0, std::cos(lean)}, {0, 1, 0}, {-std::cos(lean), 0, std::sin(lean)}};
        std::memcpy(t.axes, axes, sizeof axes);
        t.lo[0] = -radius - .1f, t.lo[1] = t.lo[2] = -.8f, t.hi[1] = t.hi[2] = .8f;
        for (int k = 0; k < 3; ++k) t.up[k] = axes[k][2];
        t.floor = -radius + .02f;
    }
    // Two rods with the ball's radius, ending at its middle; its box is far larger. The floor it sinks into must not matter.
    const float ends[4][4] = {{0, 0, 0, radius}, {0, 0, .02f, radius}, {0, 0, 0, radius}, {.02f, 0, 0, radius}};
    if (body) {
        t.flags |= outline::kBody, t.body = ends, t.parts = 2;
        for (int k = 0; k < 3; ++k) t.lo[k] = -.8f, t.hi[k] = .8f;
    }
    if (sweep) t.flags = outline::kSweep, t.phase = .5f, t.colour[0] = .2f, t.colour[2] = .3f;

    for (int round = 0; round < 40; ++round) {  // more than there are slots; the last one is checked
        const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, 0, nullptr};
        assert(!vkBeginCommandBuffer(cmd, &begin));
        VkImageMemoryBarrier b[2]{};
        for (int i = 0; i < 2; ++i) {
            b[i] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_MEMORY_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i ? deep : scene,
                    {VkImageAspectFlags(i ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1}};
        }
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
        VkBufferImageCopy copy{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {W, H, 1}};
        vkCmdCopyBufferToImage(cmd, in.b, scene, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        vkCmdCopyBufferToImage(cmd, zs.b, deep, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
        pengvin_pre_upscale_frame_t f{};
        f.size = sizeof f;
        f.device = reinterpret_cast<uintptr_t>(device);
        f.get_device_proc_addr = [](uintptr_t d, const char* name) { return reinterpret_cast<pengvin_vk_proc_fn>(vkGetDeviceProcAddr(reinterpret_cast<VkDevice>(d), name)); };
        f.cmd = reinterpret_cast<uintptr_t>(cmd);
        f.color_image = reinterpret_cast<uint64_t>(scene);
        f.depth_image = reinterpret_cast<uint64_t>(deep);
        f.color_width = W, f.color_height = H;
        if (!outline::draw(f, v, &t, 1, 3)) { std::printf("draw: %s\n", outline::problem()); return 1; }
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vkCmdCopyImageToBuffer(cmd, scene, VK_IMAGE_LAYOUT_GENERAL, out.b, 1, &copy);
        assert(!vkEndCommandBuffer(cmd));
        const VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cmd, 0, nullptr};
        assert(!vkQueueSubmit(queue, 1, &s, VK_NULL_HANDLE) && !vkQueueWaitIdle(queue));
    }

    const auto* got = static_cast<const uint16_t*>(out.at);
    int changed = 0, onBall = 0, onPole = 0, astray = 0, edge = 0, missed = 0;
    const auto near = [&](int x, int y, int r, What w) {
        for (int j = -r; j <= r; ++j)
            for (int i = -r; i <= r; ++i)
                if (x + i >= 0 && y + j >= 0 && x + i < int(W) && y + j < int(H) && what[size_t(y + j) * W + size_t(x + i)] == w) return true;
        return false;
    };
    for (int y = 0; y < int(H); ++y)
        for (int x = 0; x < int(W); ++x) {
            const size_t i = size_t(y) * W + size_t(x);
            const bool c = got[i * 4] != colour[i * 4];
            changed += c;
            onBall += c && what[i] == kBall;
            onPole += c && what[i] == kPole;
            if (c && !near(x, y, body ? 12 : 4, kBall)) ++astray;
            if ((what[i] == kWall || what[i] == kFloor) && near(x, y, 1, kBall)) ++edge, missed += !c;
        }
    std::printf("outline_test: %d pixels drawn, %d on the ball, %d on the pole before it, %d astray; %d of %d edge pixels missed\n", changed, onBall, onPole, astray, missed, edge);
    if (argc > 1) {  // a picture, exposed as the game would
        FILE* p = std::fopen(argv[1], "wb");
        std::fprintf(p, "P6 %u %u 255\n", W, H);
        for (size_t i = 0; i < W * H; ++i)
            for (int k = 0; k < 3; ++k) std::fputc(int(255 * std::pow(std::fmin(whole(got[i * 4 + size_t(k)]) * .0094f, 1.f), 1 / 2.2f)), p);
        std::fclose(p);
    }
    if (sweep) {  // a band on the ball and nothing else
        assert(onBall == changed && changed > 300 && !onPole);
        std::puts("outline_test: sweep ok");
        return 0;
    }
    if (body) {  // around the ball and nowhere else; the pole hides it. Parts that meet swell a little
        int gaps = 0;
        for (int y = 0; y < int(H); ++y)
            for (int x = 0; x < int(W); ++x) {
                const size_t i = size_t(y) * W + size_t(x);
                if (what[i] == kBall || !near(x, y, 1, kBall) || near(x, y, 12, kPole)) continue;
                bool line = false;
                for (int k = -9; k <= 9 && !line; ++k)
                    for (int j = -9; j <= 9 && !line; ++j) line = got[(size_t(y + k) * W + size_t(x + j)) * 4] != colour[(size_t(y + k) * W + size_t(x + j)) * 4];
                gaps += !line;
            }
        std::printf("outline_test: %d gaps\n", gaps);
        assert(changed > 500 && !onPole && !astray && onBall * 10 < changed && !gaps);
        std::puts("outline_test: body ok");
        return 0;
    }
    assert(changed > 500 && onPole == 0 && astray == 0 && missed * 50 < edge);
    std::printf("outline_test: %sok\n", gun ? "gun " : bag ? "bag " : "");
}
