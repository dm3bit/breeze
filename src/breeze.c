// SPDX-License-Identifier: MIT
#include "breeze.h"

const char* breeze_version(void)
{
    return BREEZE_VERSION_STRING;
}

const char* breeze_error_string(breeze_error_t error)
{
    switch (error) {
        case BREEZE_ERROR_NONE:
            return "No error";
        case BREEZE_ERROR_INVALID_ARGUMENT:
            return "Invalid argument";
        case BREEZE_ERROR_OUT_OF_MEMORY:
            return "Out of memory";
        case BREEZE_ERROR_OVERFLOW:
            return "Arithmetic overflow";
        case BREEZE_ERROR_INVALID_STRUCTURE:
            return "Invalid tree structure";
        case BREEZE_ERROR_DEPTH_LIMIT:
            return "Tree depth limit exceeded";
        case BREEZE_ERROR_UNSUPPORTED_ALIGNMENT:
            return "Unsupported memory alignment";
        default:
            return "Unknown error";
    }
}
