/**
 * @file Mailer.cpp
 * @brief Body for Email::detail::via_jobs() — compiled once into app_core.
 *        Deliberately the only thing de-inlined from Mailer.hpp: moving it
 *        here takes the platform/jobs/Jobs.hpp include out of the header, breaking
 *        the email↔jobs cycle at the header level; the jobs→email half is gone,
 *        the email handlers register themselves from core/shared/users/emails/jobs/Register.cpp.
 */

#include "platform/email/Mailer.hpp"

#include "platform/jobs/Jobs.hpp"

namespace Email {
namespace detail {

bool via_jobs() {
    if (!Jobs::is_initialized())
        return false;
    if (Config::is_initialized())
        return Config::get().get<bool>("mail.via_jobs", "MAIL_VIA_JOBS", true);
    return true;
}

}  // namespace detail
}  // namespace Email
