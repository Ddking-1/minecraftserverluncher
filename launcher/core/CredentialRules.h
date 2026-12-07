// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

// Client-side credential rules, mirroring the backend (server/api/handlers.go:
// validUsername / validPassword). They exist so the form can explain a problem
// before a request is sent; the backend stays the authority and re-validates
// everything.
namespace CredentialRules {

// 3-32 characters, ASCII letters, digits, '-' or '_'.
[[nodiscard]] bool isValidUsername(const QString &username);

// At least 8 characters. The backend applies no other rule.
[[nodiscard]] bool isValidPassword(const QString &password);

} // namespace CredentialRules
