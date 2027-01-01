#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <string>

GLFWwindow* window;
VkInstance instance;
VkSurfaceKHR surface;
VkPhysicalDevice gpu = VK_NULL_HANDLE;
VkDevice device;
VkQueue queue;
uint32_t queueFamily = 0;
VkSwapchainKHR swapchain;
std::vector<VkImage> images;
VkFormat format;
VkExtent2D extent;
std::vector<VkImageView> views;
VkCommandPool pool;
VkCommandBuffer cmd;
VkSemaphore imageReady;
std::vector<VkSemaphore> renderDone;
VkFence frameDone;
float paddleX = 350;
float ballX = 395, ballY = 300;
float speedX = 200, speedY = -250;
struct Brick { int x, y, hits; };
std::vector<Brick> bricks;

void createBricks() {
    for (int row = 0; row <5; row++) {
        int hits = 1;
        if (row < 3) hits = 2;
        if (row < 1) hits = 3;
        for (int col = 0; col < 10; col++)
            bricks.push_back({5 + col * 80, 50 + row * 28, hits});
    }
}

void createWindow() {
    if (!glfwInit()) throw std::runtime_error("GLFW failed");
glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
window = glfwCreateWindow(800, 600, "Miyabi's Breakout Clone", nullptr, nullptr);
if (!window) throw std::runtime_error("No window");
}

void createInstance() {
VkApplicationInfo app{};
app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
app.pApplicationName = "Miyabi's Breakout Clone";
app.apiVersion = VK_API_VERSION_1_3;

uint32_t extCount = 0;
const char** exts = glfwGetRequiredInstanceExtensions(&extCount);

const char* layers[] = {"VK_LAYER_KHRONOS_validation"};

VkInstanceCreateInfo info{};
info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
info.pApplicationInfo = &app;
info.enabledExtensionCount = extCount;
info.ppEnabledExtensionNames = exts;
#ifdef NDEBUG
info.enabledLayerCount = 0;   // the Windows build uses this
#else
info.enabledLayerCount = 1;   // your Linux build uses this
#endif
info.ppEnabledLayerNames = layers;

VkResult result = vkCreateInstance(&info, nullptr, &instance);
if (result != VK_SUCCESS)
    throw std::runtime_error("No instance, code " + std::to_string(result));
}

void createSurface() {
    if (glfwCreateWindowSurface(instance, window, nullptr, &surface) != VK_SUCCESS)
        throw std::runtime_error("No surface");
}

void pickPhysicalDevice() {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (count == 0) throw std::runtime_error("No GPU");

    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());

    gpu = devices[0];
    for (VkPhysicalDevice d : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(d, &props);
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            gpu = d;
    }

    VkPhysicalDeviceProperties chosen;
    vkGetPhysicalDeviceProperties(gpu, &chosen);
    std::cout << "Using " << chosen.deviceName << "\n";
}

void createLogicalDevice() {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());


    bool found = false;
    for (uint32_t i = 0; i < count; i++) {
        VkBool32 canShow = VK_FALSE;   // can it put images on your window?
        vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &canShow);
        // & checks whether the "graphics" switch is on
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && canShow) {
            queueFamily = i;
            found = true;
            break;   // stop looking
        }
    }
    if (!found) throw std::runtime_error("No usable queue");

    float priority = 1.0f;
    VkDeviceQueueCreateInfo q{};
    q.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    q.queueFamilyIndex = queueFamily;
    q.queueCount = 1;
    q.pQueuePriorities = &priority;

    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &q;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = extensions;

    VkPhysicalDeviceVulkan13Features features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features.dynamicRendering = VK_TRUE;
    info.pNext = &features;

    if (vkCreateDevice(gpu, &info, nullptr, &device) != VK_SUCCESS)
        throw std::runtime_error("No device");

    vkGetDeviceQueue(device, queueFamily, 0, &queue);
}

void createSwapchain() {
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);

    uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());

    VkSurfaceFormatKHR chosen = formats[0];
    for (VkSurfaceFormatKHR f : formats)
        if (f.format == VK_FORMAT_B8G8R8A8_SRGB &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)  // plain sRGB
        chosen = f;
    format = chosen.format;

    extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        extent.width = w;
        extent.height = h;
    }

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount)
        imageCount = caps.maxImageCount;

    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = surface;
    info.minImageCount = imageCount;
    info.imageFormat = chosen.format;
    info.imageColorSpace = chosen.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    info.clipped = VK_TRUE;

    if (vkCreateSwapchainKHR(device, &info, nullptr, &swapchain) != VK_SUCCESS)
        throw std::runtime_error("No swapchain");

    vkGetSwapchainImagesKHR(device, swapchain, &imageCount, nullptr);
    images.resize(imageCount);
    vkGetSwapchainImagesKHR(device, swapchain, &imageCount, images.data());
    std::cout << "Swapchain images: " << imageCount << "\n";
}

void createImageViews() {
    views.resize(images.size());

    for (size_t i =0; i < images.size(); i++) {
        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = images[i];
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = format;
        info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        info.subresourceRange.levelCount = 1;
        info.subresourceRange.layerCount = 1;

        if (vkCreateImageView(device, &info, nullptr, &views[i]) != VK_SUCCESS)
            throw std::runtime_error("No image view");
    }
}

void createCommandsAndSync() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamily;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS)
        throw std::runtime_error("No command pool");

    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &alloc, &cmd) != VK_SUCCESS)
        throw std::runtime_error("No command buffer");

    VkSemaphoreCreateInfo sem{};
    sem.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    vkCreateSemaphore(device, &sem, nullptr, &imageReady);
    renderDone.resize(images.size());
    for (VkSemaphore& s : renderDone)
        vkCreateSemaphore(device, &sem, nullptr, &s);

    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vkCreateFence(device, &fence, nullptr, &frameDone);
}

void changeLayout(VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags before, VkAccessFlags after, VkPipelineStageFlags start, VkPipelineStageFlags end){
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = before;
    b.dstAccessMask = after;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, start, end, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void drawFrame() {
    vkWaitForFences(device, 1, &frameDone, VK_TRUE, UINT64_MAX);
    vkResetFences(device, 1, &frameDone);

    uint32_t i;
    vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, imageReady, VK_NULL_HANDLE, &i);

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(cmd, &begin);

    VkPipelineStageFlags output =  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    changeLayout(images[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, output, output);

    VkRenderingAttachmentInfo color{};
    color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView = views[i];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{0.1f, 0.0f, 0.2f, 1.0f}};

    VkRenderingInfo render{};
    render.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    render.renderArea.extent = extent;
    render.layerCount = 1;
    render.colorAttachmentCount = 1;
    render.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &render);

    VkClearAttachment paint{};
    paint.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    paint.clearValue.color = {{1.0f, 1.0f ,1.0f, 1.0f}};

    VkClearRect paddle{};
    paddle.rect.offset = {static_cast<int32_t>(paddleX), 550};
    paddle.rect.extent = {100, 20};
    paddle.layerCount = 1;

    vkCmdClearAttachments(cmd, 1, &paint, 1, &paddle);

    VkClearRect ball{};
    ball.rect.offset = {static_cast<int32_t>(ballX), static_cast<int32_t>(ballY)};
    ball.rect.extent = {10, 10};
    ball.layerCount = 1;
    vkCmdClearAttachments(cmd, 1, &paint, 1, &ball);

    for (const Brick& b : bricks) {
        if (b.hits == 0) continue;       // don't draw broken ones

        if (b.hits == 3)      paint.clearValue.color = {{1.0f, 0.0f, 0.0f, 1.0f}};  // red
        else if (b.hits == 2) paint.clearValue.color = {{1.0f, 0.8f, 0.0f, 1.0f}};  // yellow
        else                  paint.clearValue.color = {{0.0f, 0.8f, 0.2f, 1.0f}};  // green

        VkClearRect r{};
        r.rect.offset = {b.x, b.y};
        r.rect.extent = {70, 20};
        r.layerCount = 1;
        vkCmdClearAttachments(cmd, 1, &paint, 1, &r);
    }

    vkCmdEndRendering(cmd);

    changeLayout(images[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0,
                 output, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    vkEndCommandBuffer(cmd);

    // 4. send it to the GPU
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &imageReady;
    submit.pWaitDstStageMask = &output;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &renderDone[i];
    vkQueueSubmit(queue, 1, &submit, frameDone);

    // 5. show it
    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &renderDone[i];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain;
    present.pImageIndices = &i;
    vkQueuePresentKHR(queue, &present);
}



int run(){
    createWindow();
    createInstance();
    createSurface();
    pickPhysicalDevice();
    createLogicalDevice();
    createSwapchain();
    createImageViews();
    createCommandsAndSync();
    std::cout << "Steps 1 and 2 work\n";

    double last = glfwGetTime();

    createBricks();

    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);

    double lastMouseX = 0;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        double now = glfwGetTime();
        float dt = static_cast<float>(now - last);
        last = now;

        if (dt > 0.02f) dt = 0.02f;   // never simulate a giant step

        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {  // minimized?
            glfwWaitEvents();   // sleep until something happens
            continue;           // skip moving and drawing
        }

        double mouseX, mouseY;                         // GLFW fills these in
        glfwGetCursorPos(window, &mouseX, &mouseY);    // measured from the window's top left

        int winW, winH;
        glfwGetWindowSize(window, &winW, &winH);

        // convert window units to pixels (they differ with display scaling)
        // mouse: only when it has moved
        if (winW > 0 && mouseX != lastMouseX)
            paddleX = static_cast<float>(mouseX * extent.width / winW) - 50.0f;
        lastMouseX = mouseX;

        // controller: use the first one found
        GLFWgamepadstate pad;
        for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST; j++) {
            if (!glfwGetGamepadState(j, &pad)) continue;   // nothing usable here

            float stick = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];  // -1 left, 1 right
            if (std::fabs(stick) > 0.15f)       // ignore stick drift
                paddleX += stick * 600.0f * dt;

            if (pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT])  paddleX -= 600.0f * dt;
            if (pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT]) paddleX += 600.0f * dt;
            break;
        }
            paddleX = static_cast<float>(mouseX * extent.width / winW) - 50.0f;
        if (paddleX <0) paddleX = 0;
        if (paddleX > extent.width - 100.0f) paddleX = extent.width - 100.0f;

        ballX += speedX * dt;
        ballY += speedY * dt;

        if (ballX < 0) { ballX = 0; speedX = -speedX; }
        if (ballX > extent.width - 10.0f) { ballX = extent.width - 10.0f; speedX = -speedX; }
        if (ballY < 0) { ballY = 0; speedY = -speedY; }

        if (speedY > 0 && ballY + 10 >= 550 && ballY <= 570 && ballX + 10 >= paddleX && ballX < paddleX + 100) {
            speedY = -speedY;
        }

        if (ballY > extent.height - 10.0f) { ballX = 395; ballY = 300; speedY = -250; }

        for (Brick& b : bricks) {            // & means change the real brick
            if (b.hits == 0) continue;       // already broken
            // each brick is 70 wide and 20 tall
            if (ballX + 10 >= b.x && ballX <= b.x + 70 &&
                ballY + 10 >= b.y && ballY <= b.y + 20) {
                b.hits--;

            float oldX = ballX - speedX * dt;   // where the ball just was
            float oldY = ballY - speedY * dt;
            if (oldX + 10 < b.x || oldX > b.x + 70) speedX = -speedX;  // hit a side
            else speedY = -speedY;              // hit top or bottom
            ballX = oldX;                       // step back out of the brick
            ballY = oldY;
            break;                              // one brick per frame
                }
        }

        drawFrame();
    }
    vkDeviceWaitIdle(device);

   vkDestroyFence(device, frameDone, nullptr);
    vkDestroySemaphore(device, imageReady, nullptr);
    for (VkSemaphore s : renderDone) vkDestroySemaphore(device, s, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
    for (VkImageView v : views) vkDestroyImageView(device, v, nullptr);
    vkDestroySwapchainKHR(device, swapchain, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroySurfaceKHR(instance, surface, nullptr);
    vkDestroyInstance(instance, nullptr);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

int main() {
    try {
        return run();                       // the game
    } catch (const std::exception& e) {     // one of your "throw" lines fired
        std::cout << "ERROR: " << e.what() << "\n";
        std::cout << "Press Enter to close\n";
        std::cin.get();                     // keeps the terminal open
        return 1;
    }
}
