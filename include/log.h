/*
 * Copyright (C) 2025 Samsung Electronics Co. LTD
 *
 * This software is a property of Samsung Electronics. No part of this
 * software, either material or conceptual may be copied or distributed,
 * transmitted, transcribed, stored in a retrieval system or translated
 * into any human or computer language in any form by any means, electronic,
 * mechanical, manual or otherwise, or disclosed to third parties without
 * the express written permission of Samsung Electronics.
 * (Use of the Software is restricted to non-commercial, personal or academic,
 * research purpose only)
 */

#ifndef _LOG_H_
#define _LOG_H_

#include <stdio.h>

typedef enum {
    LOG_LEVEL_DEBUG = 0,
    LOG_LEVEL_WARNING,
    LOG_LEVEL_ERROR
} LogLevel;

extern LogLevel loglevel;

void set_loglevel(LogLevel level);
void ndcDebug(const char *format, ...);
void ndcWarn(const char *format, ...);
void ndcError(const char *format, ...);

#endif // _LOG_H_