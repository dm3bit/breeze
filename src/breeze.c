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
        case BREEZE_ERROR_UNSUPPORTED_NODE:
            return "Unsupported node type";
        case BREEZE_ERROR_INVALID_STATUS:
            return "Invalid callback status";
        case BREEZE_ERROR_BUSY:
            return "Instance is busy";
        case BREEZE_ERROR_UNSUPPORTED_FEATURE:
            return "Unsupported feature";
        case BREEZE_ERROR_INVALID_UTILITY:
            return "Invalid utility score";
        case BREEZE_ERROR_WRITE_FAILED:
            return "Output write failed";
        default:
            return "Unknown error";
    }
}
