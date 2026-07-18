#pragma once

#include <format>

namespace sendspin
{
    template<typename... Args>
    void
    log_print(std::format_string<Args...> fmt, Args&&... args)
    {
        std::cout << std::format(fmt, std::forward<Args>(args)...) << std::endl;
    }

    template<typename... Args>
    void
    log_error(std::format_string<Args...> fmt, Args&&... args)
    {
        std::cerr << std::format(fmt, std::forward<Args>(args)...) << std::endl;
    }

}