#include "soc_common.h"
#include <errno.h>
#include <sys/socket.h>

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen)
{
	sockfd = soc_get_fd(sockfd);

	if(sockfd < 0) {
		errno = -sockfd;
		return -1;
	}

	int dev = FindDevice("soc:");
	if(dev < 0) {
		errno = ENODEV;
		return -1;
	}

	int ret = net_accept(sockfd, addr, addrlen);
	if (ret < 0 ) {
		errno = -ret;
		return -1;
	}

	// take a handle only for a real connection, a failed (EAGAIN) accept must not use one
	int fd = __alloc_handle(dev);
	if(fd < 0) {
		net_close(ret);
		// __alloc_handle() already sets errno
		return -1;
	}

	__handle *handle = __get_handle(fd);
	// __alloc_handle() already sets handle->device and handle->fileStruct
	*(Handle*)handle->fileStruct = ret;

	return fd;
}
