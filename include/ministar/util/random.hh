/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <cstddef>
#include <string>

namespace ministar {

/// Returns nbytes of random data as a lowercase hex string (2 * nbytes chars).
std::string random_token(size_t nbytes);

}
