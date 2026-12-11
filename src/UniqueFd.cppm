module;

#include <arpa/inet.h>
#include <cassert>
#include <netdb.h>
#include <unistd.h>

export module UniqueFd;

import std;

/*
UniqueFd is a move-only non-throwing class that aims to prevent unintentional
file descriptor leaks. It uses the destructor to close the fd upon lifetime
expiry. It is expected from the user to ensure that fd >= 0 before passing it.

Example usage:

int fd = ::socket(AF_INET, SOCK_STREAM, 0);
if (fd < 0) { handle_error(); }
UniqueFd obj{fd};
*/

export class UniqueFd
{
	int fd_ = -1;

public:
	explicit UniqueFd(int fd) noexcept : fd_{fd}
	{
		assert(fd >= 0);
	}

	UniqueFd(UniqueFd &&obj) noexcept : fd_{std::exchange(obj.fd_, -1)}
	{
	}

	auto operator=(UniqueFd &&obj) noexcept -> UniqueFd &
	{
		if (this == &obj)
		{
			return *this;
		}
		if (fd_ >= 0)
		{
			::close(fd_);
		}
		fd_ = std::exchange(obj.fd_, -1);
		return *this;
	}

	~UniqueFd()
	{
		if (fd_ >= 0)
		{
			::close(fd_);
		}
	}

	[[nodiscard]] auto get_fd() const noexcept -> int
	{
		return fd_;
	}

	UniqueFd(const UniqueFd &) = delete;
	auto operator=(const UniqueFd &) -> UniqueFd & = delete;
};