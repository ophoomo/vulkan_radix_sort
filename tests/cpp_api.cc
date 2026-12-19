/* Smoke test: callers may use C++ while the implementation is compiled as C. */
#include "vk_radix_sort.h"

extern "C" void vrdxC_apiLinkCheck();

int main() {
  VrdxSorterCreateInfo createInfo{};
  VrdxSorterStorageRequirements requirements{};
  VrdxSortInfo sortInfo{};
  VrdxSorter sorter = nullptr;

  (void)&createInfo;
  (void)&requirements;
  (void)&sortInfo;
  (void)sorter;

  (void)&vrdxCreateSorter;
  (void)&vrdxDestroySorter;
  (void)&vrdxGetSorterStorageRequirements;
  (void)&vrdxCmdSort;

  vrdxC_apiLinkCheck();
  return 0;
}
