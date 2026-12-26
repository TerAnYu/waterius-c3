#include "auth.h"
#include <mbedtls/sha256.h>

AuthManager auth;

AuthManager::AuthManager() {
    for (uint8_t i = 0; i < MAX_SESSIONS; i++) {
        sessions_[i].active = false;
        sessions_[i].session_id[0] = '\0';
        sessions_[i].created_at = 0;
    }
}

void AuthManager::begin() {
    // nothing to init
}

void AuthManager::sha256(const char* input, char* output) {
    uint8_t hash[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    mbedtls_sha256_update(&ctx, (const unsigned char*)input, strlen(input));
    mbedtls_sha256_finish(&ctx, hash);
    mbedtls_sha256_free(&ctx);

    for (uint8_t i = 0; i < 32; i++) {
        sprintf(output + i * 2, "%02x", hash[i]);
    }
    output[64] = '\0';
}

void AuthManager::generateUUID(char* uuid) {
    uint8_t raw[16];
    for (uint8_t i = 0; i < 16; i++) {
        raw[i] = (uint8_t)(esp_random() & 0xFF);
    }
    raw[6] = (raw[6] & 0x0F) | 0x40;
    raw[8] = (raw[8] & 0x3F) | 0x80;

    snprintf(uuid, 37,
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        raw[0], raw[1], raw[2], raw[3],
        raw[4], raw[5], raw[6], raw[7],
        raw[8], raw[9], raw[10], raw[11],
        raw[12], raw[13], raw[14], raw[15]);
}

bool AuthManager::isAuthRequired() const {
    const Settings& s = config.get();
    return strlen(s.password_hash) > 0;
}

bool AuthManager::login(const char* login, const char* password, char* session_id_out, size_t session_id_len) {
    const Settings& s = config.get();

    if (strcmp(s.login, login) != 0) return false;

    char hash[65];
    sha256(password, hash);

    if (strlen(s.password_hash) > 0 && strcmp(s.password_hash, hash) != 0) {
        return false;
    }

    cleanupExpired();

    int8_t slot = findFreeSession();
    if (slot < 0) {
        slot = 0;
    }

    generateUUID(sessions_[slot].session_id);
    sessions_[slot].created_at = millis();
    sessions_[slot].active = true;

    if (session_id_out && session_id_len > 0) {
        strncpy(session_id_out, sessions_[slot].session_id, session_id_len - 1);
        session_id_out[session_id_len - 1] = '\0';
    }

    return true;
}

void AuthManager::logout(const char* session_id) {
    int8_t idx = findSession(session_id);
    if (idx >= 0) {
        sessions_[idx].active = false;
        sessions_[idx].session_id[0] = '\0';
    }
}

bool AuthManager::validateSession(const char* session_id) const {
    if (!isAuthRequired()) return true;
    if (!session_id || strlen(session_id) == 0) return false;

    int8_t idx = findSession(session_id);
    if (idx < 0) return false;
    if (!sessions_[idx].active) return false;

    if (millis() - sessions_[idx].created_at > SESSION_TIMEOUT_MS) {
        return false;
    }

    return true;
}

int8_t AuthManager::findSession(const char* session_id) const {
    for (uint8_t i = 0; i < MAX_SESSIONS; i++) {
        if (sessions_[i].active && strcmp(sessions_[i].session_id, session_id) == 0) {
            return i;
        }
    }
    return -1;
}

int8_t AuthManager::findFreeSession() const {
    for (uint8_t i = 0; i < MAX_SESSIONS; i++) {
        if (!sessions_[i].active) return i;
    }
    return -1;
}

void AuthManager::cleanupExpired() {
    for (uint8_t i = 0; i < MAX_SESSIONS; i++) {
        if (sessions_[i].active &&
            millis() - sessions_[i].created_at > SESSION_TIMEOUT_MS) {
            sessions_[i].active = false;
            sessions_[i].session_id[0] = '\0';
        }
    }
}

void AuthManager::changePassword(const char* new_password) {
    Settings& s = config.get();
    sha256(new_password, s.password_hash);
    config.save();

    for (uint8_t i = 0; i < MAX_SESSIONS; i++) {
        sessions_[i].active = false;
        sessions_[i].session_id[0] = '\0';
    }
}

void AuthManager::changeLogin(const char* new_login) {
    Settings& s = config.get();
    strncpy(s.login, new_login, LOGIN_LEN - 1);
    s.login[LOGIN_LEN - 1] = '\0';
    config.save();
}
