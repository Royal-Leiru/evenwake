import sys; p=sys.argv[1]+'/src/freedreno/vulkan/tu_knl_kgsl.cc'; s=open(p,encoding='utf-8',newline='').read()
def r(a,b):
    global s
    assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
r('''static int
kgsl_device_init(struct tu_device *dev)
{
   dev->fd = dev->physical_device->local_fd;
''' if 'static int\nkgsl_device_init' in s else '''kgsl_device_init(struct tu_device *dev)
{
   dev->fd = dev->physical_device->local_fd;
''','''@@HEAD@@kgsl_device_init(struct tu_device *dev)
{
   dev->fd = dev->physical_device->local_fd;
   dev->vk.copy_sync_payloads = kgsl_copy_sync_payloads;
''')
i=s.index('@@HEAD@@'); j=s.rindex('\nstatic ',0,i)+1
fn='''/* vk_device::copy_sync_payloads: the signals take the union of the waits' payloads, without the queue. An
 * empty kgsl submission does the same but adds the queue's last timestamp, so an image handed to Android
 * (vk_common_QueueSignalReleaseImageANDROID) after later work was submitted waited for that work as well,
 * and the hand-over needed the queue's lock. All waits are pending or done here (the caller waits for that).
 */
static VkResult
kgsl_copy_sync_payloads(struct vk_device *vk_device,
                        uint32_t wait_count, const struct vk_sync_wait *waits,
                        uint32_t signal_count, const struct vk_sync_signal *signals)
{
   struct tu_device *device = container_of(vk_device, struct tu_device, vk);
   const struct kgsl_syncobj *in[wait_count + 1];
   for (uint32_t i = 0; i < wait_count; i++)
      in[i] = &container_of(waits[i].sync, struct vk_kgsl_syncobj, vk)->syncobj;

   struct kgsl_syncobj merged;
   VkResult result = kgsl_syncobj_merge(device, in, wait_count, &merged);
   if (result != VK_SUCCESS)
      return result;
   if (merged.state == KGSL_SYNCOBJ_STATE_UNSIGNALED) {
      kgsl_syncobj_destroy(&merged);
      return vk_errorf(device, VK_ERROR_UNKNOWN, "a payload to copy was not submitted");
   }

   for (uint32_t i = 0; i < signal_count && result == VK_SUCCESS; i++) {
      struct kgsl_syncobj copy;
      result = kgsl_syncobj_dup(device, &merged, &copy);
      if (result != VK_SUCCESS)
         break;
      struct kgsl_syncobj *out =
         &container_of(signals[i].sync, struct vk_kgsl_syncobj, vk)->syncobj;
      kgsl_syncobj_reset(out);
      *out = copy;
   }
   kgsl_syncobj_destroy(&merged);
   return result;
}

'''
s=s[:j]+fn+s[j:]; s=s.replace('@@HEAD@@',''); open(p,'w',encoding='utf-8',newline='').write(s)
p=sys.argv[1]+'/src/freedreno/vulkan/tu_device.cc'; s=open(p,encoding='utf-8',newline='').read()
r('''"Mesa " PACKAGE_VERSION MESA_GIT_SHA1 "%s%s",''','''"Mesa " PACKAGE_VERSION MESA_GIT_SHA1 "%s%s%s",''')
r('''tu_supports_oq_wfi(pdevice->info) ? " [tu-oq-wfi]" : "");''','''tu_supports_oq_wfi(pdevice->info) ? " [tu-oq-wfi]" : "",
            /* tu_knl_kgsl.cc kgsl_copy_sync_payloads: a present needs no submission */
            is_kgsl(pdevice->instance) ? " [tu-sync-copy]" : "");''')
open(p,'w',encoding='utf-8',newline='').write(s)
