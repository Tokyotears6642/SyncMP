#pragma once
#include "version.h"
#include <string_view>

namespace syncmp::updates {
enum class Status { current, newer, unavailable };
inline constexpr char welcome[] =
    "Ingresá al Discord de Tokyotears para ver las actualizaciones: https://discord.gg/UA5NXUMsGR";
inline constexpr const char* message(Status result) {
    switch(result){
        case Status::current: return "última versión instalada.";
        case Status::newer: return "Nueva versión disponible. Consulta el discord o el github.";
        default: return "No se pudo comprobar la versión.";
    }
}
Status compareRelease(std::string_view json, std::string_view installed=SYNCMP_VERSION) noexcept;
Status check() noexcept;
}
