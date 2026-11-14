// Guest test (Darling, iokitd running): IOSurfaceRoot selector 13.
//
// IOSurface.framework (as the dyld cache serves it) calls selector 13 right after opening the connection, with no
// scalar or struct input, no scalar output and a 40-byte struct output, and aborts with "IOSurface.framework versus
// IOSurface.kext version mismatch" when iokitd answers kIOReturnUnsupported. On a real Mac (macOS 26.1, our own probe
// darling_probe3) that call succeeds with a fixed reply, and any other struct output size answers kIOReturnBadArgument.
//
// Checks, with the answers the real service gave:
//   - selector 13 with a 40-byte struct output succeeds, returns 40 bytes, the ten uint32 words
//     16383 127 32768 0 16384 0 16384 0 65536 0, and the same again on a second call;
//   - output sizes 0, 4, 36, 39, 41, 44, 48, 128 and 4096 answer kIOReturnBadArgument (the real service did for 4 to 4096);
//   - a scalar input on an otherwise right call answers kIOReturnBadArgument (iokitd's method table checks the scalar input
//     count; NEEDS-REAL-MAC whether the real service does);
//   - iokitd is alive afterwards: selector 5 (a gap) still answers kIOReturnUnsupported.
// Prints PASS or the first FAIL; exit status 0 on PASS. Build as get-matching-service.c, without RAW_MIG.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach.h>
#include <stdint.h>

typedef mach_port_t io_object_t, io_service_t, io_connect_t;

#define kIOReturnUnsupported ((kern_return_t)0xe00002c7)
#define kIOReturnBadArgument ((kern_return_t)0xe00002c2)

extern kern_return_t IOMasterPort(mach_port_t, mach_port_t*);
extern void* IOServiceMatching(const char*);
extern io_service_t IOServiceGetMatchingService(mach_port_t, void*);
extern kern_return_t IOObjectRelease(io_object_t);
extern kern_return_t IOServiceOpen(io_service_t, task_t, uint32_t, io_connect_t*);
extern kern_return_t IOServiceClose(io_connect_t);
extern kern_return_t IOConnectCallMethod(io_connect_t, uint32_t, const uint64_t*, uint32_t, const void*, size_t, uint64_t*, uint32_t*, void*, size_t*);

static const uint32_t expected[10] = {16383, 127, 32768, 0, 16384, 0, 16384, 0, 65536, 0};

static void expect_kr(kern_return_t got, kern_return_t want, const char* what)
{
	if (got != want) {
		printf("FAIL: %s: got %#x, want %#x\n", what, (unsigned) got, (unsigned) want);
		exit(1);
	}
}

static void expect_reply(io_connect_t connect, const char* what)
{
	uint32_t out[10];
	memset(out, 0xAA, sizeof(out));
	size_t outSize = sizeof(out);
	expect_kr(IOConnectCallMethod(connect, 13, NULL, 0, NULL, 0, NULL, NULL, out, &outSize), KERN_SUCCESS, what);
	if (outSize != sizeof(out) || memcmp(out, expected, sizeof(out)) != 0) {
		printf("FAIL: %s: reply is %zu bytes, words differ from the real service's\n", what, outSize);
		exit(1);
	}
}

static void expect_bad_size(io_connect_t connect, size_t size)
{
	static char out[4096];
	size_t outSize = size;
	char what[64];
	snprintf(what, sizeof(what), "selector 13, struct output %zu", size);
	memset(out, 0xAA, sizeof(out));
	expect_kr(IOConnectCallMethod(connect, 13, NULL, 0, NULL, 0, NULL, NULL, size ? out : NULL, size ? &outSize : NULL), kIOReturnBadArgument, what);
}

int main(void)
{
	mach_port_t master = MACH_PORT_NULL;
	if (IOMasterPort(MACH_PORT_NULL, &master) != KERN_SUCCESS || !MACH_PORT_VALID(master)) {
		printf("FAIL: IOMasterPort\n");
		return 1;
	}
	io_service_t surface = IOServiceGetMatchingService(master, IOServiceMatching("IOSurfaceRoot"));
	if (!MACH_PORT_VALID(surface)) {
		printf("FAIL: IOSurfaceRoot not found\n");
		return 1;
	}
	io_connect_t connect = 0;
	expect_kr(IOServiceOpen(surface, mach_task_self(), 0, &connect), KERN_SUCCESS, "IOServiceOpen(IOSurfaceRoot, 0)");

	expect_reply(connect, "selector 13, struct output 40");
	expect_reply(connect, "selector 13, struct output 40, second call");

	static const size_t bad[] = {0, 4, 36, 39, 41, 44, 48, 128, 4096};
	for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); i++)
		expect_bad_size(connect, bad[i]);

	uint64_t scalar = 0;
	uint32_t out[10];
	size_t outSize = sizeof(out);
	expect_kr(IOConnectCallMethod(connect, 13, &scalar, 1, NULL, 0, NULL, NULL, out, &outSize), kIOReturnBadArgument, "selector 13 with a scalar input");

	expect_kr(IOConnectCallMethod(connect, 5, NULL, 0, NULL, 0, NULL, NULL, NULL, NULL), kIOReturnUnsupported, "selector 5 after selector 13");

	expect_kr(IOServiceClose(connect), KERN_SUCCESS, "IOServiceClose");
	IOObjectRelease(surface);
	printf("PASS\n");
	return 0;
}
