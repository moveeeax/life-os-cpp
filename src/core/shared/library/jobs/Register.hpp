/**
 * @file Register.hpp
 * @brief The media library's job handler (media_sweep), registered into the
 *        dispatcher by Core::register_job_handlers() (src/app/JobHandlers.cpp).
 *        The handler itself is core/shared/library/jobs/MediaSweep.hpp; this declaration
 *        keeps the registration call free of its includes.
 */

#pragma once

namespace Jobs {
class Dispatcher;
}

namespace Media {

/// Registers media_sweep into @p d.
void register_jobs(Jobs::Dispatcher& d);

}  // namespace Media
