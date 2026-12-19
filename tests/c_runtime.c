/* End-to-end smoke test: implementation compiled as C sorts keys through Vulkan. */
#define VRDX_IMPLEMENTATION
#include "vk_radix_sort.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 65536u

#define SKIP_RETURN_CODE 77

static int skip(const char* reason) {
  printf("SKIP: %s\n", reason);
  return SKIP_RETURN_CODE;
}

static VkBuffer create_buffer(VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage) {
  VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size = size;
  info.usage = usage;
  VkBuffer buffer = VK_NULL_HANDLE;
  if (vkCreateBuffer(device, &info, NULL, &buffer) != VK_SUCCESS) {
    printf("vkCreateBuffer failed\n");
    exit(1);
  }
  return buffer;
}

static VkDeviceMemory alloc_and_bind(VkDevice device, VkPhysicalDevice gpu, VkBuffer buffer) {
  VkMemoryRequirements requirements;
  vkGetBufferMemoryRequirements(device, buffer, &requirements);

  VkPhysicalDeviceMemoryProperties properties;
  vkGetPhysicalDeviceMemoryProperties(gpu, &properties);
  uint32_t memoryType = 0;
  for (; memoryType < properties.memoryTypeCount; ++memoryType) {
    VkMemoryPropertyFlags flags = properties.memoryTypes[memoryType].propertyFlags;
    if ((requirements.memoryTypeBits & (1u << memoryType)) &&
        (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
        (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
      break;
  }
  if (memoryType == properties.memoryTypeCount) {
    printf("no host-visible coherent memory type\n");
    exit(1);
  }

  VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  info.allocationSize = requirements.size;
  info.memoryTypeIndex = memoryType;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  if (vkAllocateMemory(device, &info, NULL, &memory) != VK_SUCCESS) {
    printf("vkAllocateMemory failed\n");
    exit(1);
  }
  vkBindBufferMemory(device, buffer, memory, 0);
  return memory;
}

static int compare_u32(const void* a, const void* b) {
  uint32_t x = *(const uint32_t*)a;
  uint32_t y = *(const uint32_t*)b;
  return (x > y) - (x < y);
}

int main(void) {
  VkApplicationInfo application = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  application.apiVersion = VK_API_VERSION_1_4;
  VkInstanceCreateInfo instanceInfo = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  instanceInfo.pApplicationInfo = &application;

  VkInstance instance = VK_NULL_HANDLE;
  if (vkCreateInstance(&instanceInfo, NULL, &instance) != VK_SUCCESS)
    return skip("cannot create a Vulkan instance");

  uint32_t gpuCount = 0;
  vkEnumeratePhysicalDevices(instance, &gpuCount, NULL);
  if (gpuCount == 0) return skip("no Vulkan physical device");
  VkPhysicalDevice gpu = VK_NULL_HANDLE;
  vkEnumeratePhysicalDevices(instance, &gpuCount, &gpu);

  uint32_t familyCount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, NULL);
  VkQueueFamilyProperties families[16];
  if (familyCount > 16) familyCount = 16;
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, families);
  uint32_t family = 0;
  while (family < familyCount && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) ++family;
  if (family == familyCount) return skip("no compute queue family");

  float priority = 1.0f;
  VkDeviceQueueCreateInfo queueInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  queueInfo.queueFamilyIndex = family;
  queueInfo.queueCount = 1;
  queueInfo.pQueuePriorities = &priority;

  VkPhysicalDeviceVulkan13Features features13 = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  features13.synchronization2 = VK_TRUE;
  VkPhysicalDeviceVulkan14Features features14 = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};
  features14.pNext = &features13;
  features14.pushDescriptor = VK_TRUE;

  VkDeviceCreateInfo deviceInfo = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  deviceInfo.pNext = &features14;
  deviceInfo.queueCreateInfoCount = 1;
  deviceInfo.pQueueCreateInfos = &queueInfo;

  VkDevice device = VK_NULL_HANDLE;
  if (vkCreateDevice(gpu, &deviceInfo, NULL, &device) != VK_SUCCESS)
    return skip("device does not support Vulkan 1.4 push descriptors / synchronization2");

  VkQueue queue = VK_NULL_HANDLE;
  vkGetDeviceQueue(device, family, 0, &queue);

  VrdxSorterCreateInfo sorterInfo = {gpu, device, VK_NULL_HANDLE};
  VrdxSorter sorter = NULL;
  if (vrdxCreateSorter(&sorterInfo, &sorter) != VK_SUCCESS) {
    printf("vrdxCreateSorter failed\n");
    return 1;
  }

  VrdxSorterStorageRequirements requirements = {0};
  vrdxGetSorterStorageRequirements(sorter, N, VRDX_SORT_MODE_KEYS_ONLY, &requirements);

  VkBuffer keys =
      create_buffer(device, N * sizeof(uint32_t),
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                        VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  VkBuffer storage = create_buffer(device, requirements.size,
                                   requirements.usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  VkDeviceMemory keysMemory = alloc_and_bind(device, gpu, keys);
  VkDeviceMemory storageMemory = alloc_and_bind(device, gpu, storage);

  uint32_t* input = NULL;
  vkMapMemory(device, keysMemory, 0, N * sizeof(uint32_t), 0, (void**)&input);
  uint32_t state = 12345;
  for (uint32_t i = 0; i < N; ++i) {
    state = state * 1664525u + 1013904223u;
    input[i] = state;
  }
  uint32_t* expected = (uint32_t*)malloc(sizeof(uint32_t) * N);
  if (!expected) return 1;
  memcpy(expected, input, sizeof(uint32_t) * N);
  qsort(expected, N, sizeof(uint32_t), compare_u32);
  vkUnmapMemory(device, keysMemory);

  VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.queueFamilyIndex = family;
  VkCommandPool pool = VK_NULL_HANDLE;
  vkCreateCommandPool(device, &poolInfo, NULL, &pool);

  VkCommandBufferAllocateInfo commandInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  commandInfo.commandPool = pool;
  commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  commandInfo.commandBufferCount = 1;
  VkCommandBuffer command = VK_NULL_HANDLE;
  vkAllocateCommandBuffers(device, &commandInfo, &command);

  VkCommandBufferBeginInfo beginInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(command, &beginInfo);

  VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  barrier.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
  barrier.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
  barrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
  VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dependency.memoryBarrierCount = 1;
  dependency.pMemoryBarriers = &barrier;
  vkCmdPipelineBarrier2(command, &dependency);

  VrdxSortInfo sortInfo = {0};
  sortInfo.elementCount = N;
  sortInfo.keysBuffer = keys;
  sortInfo.storageBuffer = storage;
  vrdxCmdSort(command, sorter, &sortInfo);

  barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
  barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
  barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
  vkCmdPipelineBarrier2(command, &dependency);
  vkEndCommandBuffer(command);

  VkSubmitInfo submitInfo = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submitInfo.commandBufferCount = 1;
  submitInfo.pCommandBuffers = &command;
  vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
  vkQueueWaitIdle(queue);

  vkMapMemory(device, keysMemory, 0, N * sizeof(uint32_t), 0, (void**)&input);
  int ok = 1;
  for (uint32_t i = 0; i < N; ++i) {
    if (input[i] != expected[i]) {
      printf("mismatch at %u: %u != %u\n", i, input[i], expected[i]);
      ok = 0;
      break;
    }
  }
  vkUnmapMemory(device, keysMemory);

  free(expected);
  vkFreeCommandBuffers(device, pool, 1, &command);
  vkDestroyCommandPool(device, pool, NULL);
  vkFreeMemory(device, storageMemory, NULL);
  vkFreeMemory(device, keysMemory, NULL);
  vkDestroyBuffer(device, storage, NULL);
  vkDestroyBuffer(device, keys, NULL);
  vrdxDestroySorter(sorter);
  vkDestroyDevice(device, NULL);
  vkDestroyInstance(instance, NULL);

  printf(ok ? "C implementation sorted N=%u correctly\n" : "FAILED N=%u\n", N);
  return ok ? 0 : 1;
}
