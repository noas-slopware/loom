#include "Job.h"

#include <exception>
#include <thread>

namespace loom::base {

void startJob(std::function<void()> body, std::function<void(const std::string &)> failed)
{
    std::thread([body = std::move(body), failed = std::move(failed)] {
        std::string why;
        try {
            body();
            return;
        } catch (const std::exception &e) {
            why = e.what();
        } catch (...) {
            why = "unknown exception";
        }
        failed(why);
    }).detach();
}

} // namespace loom::base
