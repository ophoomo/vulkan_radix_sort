/* Smoke test: the single-header implementation must compile as C99. */
#define VRDX_IMPLEMENTATION
#include "vk_radix_sort.h"

/* Called from the C++ translation unit to verify C linkage across languages. No Vulkan command
 * is invoked with a dummy handle; taking the addresses is enough to check symbol linkage. */
void vrdxC_apiLinkCheck(void) {
  VrdxSorter sorter = NULL;
  VrdxSorterCreateInfo createInfo = {0};
  VrdxSorterStorageRequirements requirements = {0};
  VrdxSortInfo sortInfo = {0};
  VkCommandBuffer commandBuffer = VK_NULL_HANDLE;

  (void)sorter;
  (void)&createInfo;
  (void)&requirements;
  (void)&sortInfo;
  (void)&commandBuffer;

  (void)&vrdxCreateSorter;
  (void)&vrdxDestroySorter;
  (void)&vrdxGetSorterStorageRequirements;
  (void)&vrdxCmdSort;
}
