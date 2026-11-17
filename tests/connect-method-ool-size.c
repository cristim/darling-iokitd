// Guest test (Darling, iokitd running): the ool_output_size of an io_connect_method reply.
//
// is_io_connect_method copies args.structureOutputDescriptorSize into *ool_output_size on every call, but nothing ever
// set that field of its stack-local IOExternalMethodArguments, so each successful reply carried 8 bytes of iokitd stack.
// iokitd has no out-of-line output, so for a call that has none the size must be 0. The test first runs a registry
// property request so the stack the reply is built on holds non-zero residue.
//
// Uses the raw MIG user stub (io_connect_method), because IOConnectCallMethod discards this field for an inband output.
// The call needs a method that succeeds; IOSurfaceRoot selector 13 (see surface-selector-13.c) is the only one. On an
// iokitd where it answers kIOReturnUnsupported the test prints SKIP and exits 0.
// Prints PASS, SKIP or the first FAIL; exit status 0 on PASS or SKIP.
//
// Build as get-matching-service.c with RAW_MIG: this file plus the generated MIG user stubs, linked against Darling's IOKit.
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef mach_port_t io_object_t, io_service_t, io_connect_t;
typedef char io_struct_inband_t[4096];
typedef uint64_t io_scalar_inband64_t[16];

#define kIOReturnUnsupported ((kern_return_t)0xe00002c7)

extern kern_return_t IOMasterPort(mach_port_t, mach_port_t*);
extern void* IOServiceMatching(const char*);
extern io_service_t IOServiceGetMatchingService(mach_port_t, void*);
extern kern_return_t IOObjectRelease(io_object_t);
extern kern_return_t IOServiceOpen(io_service_t, task_t, uint32_t, io_connect_t*);
extern kern_return_t IOServiceClose(io_connect_t);
extern kern_return_t IORegistryEntryCreateCFProperties(io_object_t, void**, void*, uint32_t);
extern void CFRelease(void*);
extern kern_return_t io_connect_method(mach_port_t, uint32_t, uint64_t*, mach_msg_type_number_t, char*, mach_msg_type_number_t,
	mach_vm_address_t, mach_vm_size_t, char*, mach_msg_type_number_t*, uint64_t*, mach_msg_type_number_t*, mach_vm_address_t, mach_vm_size_t*);

int main(void)
{
	mach_port_t master = MACH_PORT_NULL;
	if (IOMasterPort(MACH_PORT_NULL, &master) != KERN_SUCCESS || !MACH_PORT_VALID(master)) {
		printf("FAIL: IOMasterPort\n");
		return 1;
	}
	io_service_t surface = IOServiceGetMatchingService(master, IOServiceMatching("IOSurfaceRoot"));
	io_connect_t connect = 0;
	if (!MACH_PORT_VALID(surface) || IOServiceOpen(surface, mach_task_self(), 0, &connect) != KERN_SUCCESS) {
		printf("FAIL: cannot open IOSurfaceRoot\n");
		return 1;
	}

	for (int round = 0; round < 3; round++) {
		// Leave non-zero residue (pointers, lengths) on iokitd's stack: a field nothing initialised then reads as garbage
		// instead of by luck as 0.
		void* props = NULL;
		IORegistryEntryCreateCFProperties(surface, &props, NULL, 0);
		if (props)
			CFRelease(props);
		char out[4096];
		uint64_t scalarOut[16];
		mach_msg_type_number_t outCnt = 40, scalarCnt = 0;
		mach_vm_size_t oolOutSize = 0;
		kern_return_t kr = io_connect_method(connect, 13, NULL, 0, NULL, 0, 0, 0, out, &outCnt, scalarOut, &scalarCnt, 0, &oolOutSize);
		if (kr == kIOReturnUnsupported) {
			printf("SKIP: IOSurfaceRoot selector 13 is not implemented, no inband call succeeds\n");
			return 0;
		}
		if (kr != KERN_SUCCESS) {
			printf("FAIL: io_connect_method selector 13 (round %d): %#x\n", round + 1, (unsigned) kr);
			return 1;
		}
		if (oolOutSize != 0) {
			printf("FAIL: round %d: ool_output_size of an inband-only reply is %#llx, want 0\n", round + 1, (unsigned long long) oolOutSize);
			return 1;
		}
	}

	IOServiceClose(connect);
	IOObjectRelease(surface);
	printf("PASS\n");
	return 0;
}
