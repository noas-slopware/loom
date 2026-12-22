package codes.noa.arc.proto

import kotlinx.serialization.json.Json

val ArcJson = Json {
    ignoreUnknownKeys = true
    explicitNulls = false
    coerceInputValues = true
    isLenient = true
    encodeDefaults = true
}
