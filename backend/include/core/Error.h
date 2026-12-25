#pragma once
#include <stdexcept>
#include <string>
namespace sw {
// Anything a user can cause. Becomes {"error":{"code","message"}} with this HTTP status.
struct ApiError : std::runtime_error {
    int status;
    std::string code;
    int retryAfterSec;
    ApiError(int s, std::string c, const std::string& m, int retry = 0)
        : std::runtime_error(m), status(s), code(std::move(c)), retryAfterSec(retry) {}
};
inline ApiError notFound(const std::string& what) {
    return ApiError(404, "not_found", what + " was not found.");
}
inline ApiError badInput(const std::string& m) {
    return ApiError(400, "invalid_input", m);
}
inline ApiError forbidden(const std::string& m) {
    return ApiError(403, "forbidden", m);
}
}  // namespace sw
