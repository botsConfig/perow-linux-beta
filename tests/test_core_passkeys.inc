// HOR EYE US Passkeys.
namespace pk = horeyeus::passkeys;

namespace {

std::string bytes_hex(const pk::Bytes& b) {
    static const char* k = "0123456789abcdef";
    std::string s;
    for (uint8_t c : b) { s.push_back(k[c >> 4]); s.push_back(k[c & 15]); }
    return s;
}

pk::Bytes cbor_int(int64_t v) { pk::CborWriter w; w.integer(v); return w.out; }

#if defined(__linux__)
struct ScriptedResponse {
    bool ok = true;
    std::string pin;
    std::string confirm;
    size_t index = 0;
};

class ScriptedUi final : public pk::PromptUi {
public:
    std::vector<ScriptedResponse> script;
    std::vector<pk::PromptRequest> seen;
    bool prompt(const pk::PromptRequest& request, pk::PromptResult& result) override {
        seen.push_back(request);
        if (script.empty()) return false;
        ScriptedResponse r = script.front();
        script.erase(script.begin());
        if (!r.ok) return false;
        result.pin = r.pin;
        result.pin_confirm = r.confirm;
        result.account_index = r.index;
        return true;
    }
};

std::string create_request(const std::string& rp_id, const std::string& user_id_b64, const std::string& name,
                           const std::string& extra = "", const std::string& params = "[{\"type\":\"public-key\",\"alg\":-7}]") {
    return "{\"token\":\"t\",\"op\":\"create\",\"requestId\":\"r1\",\"timeout\":60000,\"publicKey\":{"
           "\"challenge\":\"Y2hhbGxlbmdlLWNyZWF0ZQ\",\"rp\":{\"name\":\"Example <Corp>\"" +
           (rp_id.empty() ? std::string() : ",\"id\":\"" + rp_id + "\"") +
           "},\"user\":{\"id\":\"" + user_id_b64 + "\",\"name\":\"" + name + "\",\"displayName\":\"" + name +
           " Display\"},\"pubKeyCredParams\":" + params + ",\"extensions\":{\"credProps\":true}" + extra + "}}";
}

std::string get_request(const std::string& allow_json = "[]", const std::string& rp = "example.com") {
    return "{\"token\":\"t\",\"op\":\"get\",\"requestId\":\"r2\",\"timeout\":60000,\"publicKey\":{"
           "\"challenge\":\"Z2V0LWNoYWxsZW5nZQ\",\"rpId\":\"" + rp + "\",\"allowCredentials\":" + allow_json + "}}";
}
#endif

}  // namespace

static int run_passkey_tests() {
    std::error_code ec;

    // ==================== BASE64URL ====================
    const std::pair<const char*, const char*> b64v[] = {
        {"", ""}, {"f", "Zg"}, {"fo", "Zm8"}, {"foo", "Zm9v"}, {"foob", "Zm9vYg"}, {"fooba", "Zm9vYmE"}, {"foobar", "Zm9vYmFy"}};
    for (const auto& v : b64v) {
        CHECK(pk::b64url_encode(std::string(v.first)) == v.second, "b64url_encode RFC 4648 vector " << v.first);
        pk::Bytes d;
        CHECK(pk::b64url_decode(v.second, d) && std::string(d.begin(), d.end()) == v.first, "b64url_decode vector " << v.second);
    }
    CHECK(pk::b64url_encode(pk::Bytes{0xfb, 0xff, 0xbf}) == "-_-_", "b64url uses the URL-safe alphabet");
    {
        pk::Bytes d;
        CHECK(pk::b64url_decode("Zg==", d) && d.size() == 1 && d[0] == 'f', "b64url_decode accepts trailing padding");
        CHECK(!pk::b64url_decode("Zm9v+", d) && !pk::b64url_decode("Z", d) && !pk::b64url_decode("Zm9v/w", d),
              "b64url_decode rejects the standard alphabet and impossible lengths");
    }

    // ==================== CBOR AND COSE BYTES ====================
    CHECK(bytes_hex(cbor_int(0)) == "00" && bytes_hex(cbor_int(23)) == "17" && bytes_hex(cbor_int(24)) == "1818" &&
              bytes_hex(cbor_int(500)) == "1901f4" && bytes_hex(cbor_int(70000)) == "1a00011170",
          "CBOR unsigned integer encodings");
    CHECK(bytes_hex(cbor_int(-1)) == "20" && bytes_hex(cbor_int(-7)) == "26" && bytes_hex(cbor_int(-24)) == "37" &&
              bytes_hex(cbor_int(-25)) == "3818" && bytes_hex(cbor_int(-257)) == "390100",
          "CBOR negative integer encodings");
    {
        pk::CborWriter w;
        w.text("fmt");
        w.bytes(pk::Bytes(32, 0xAB));
        w.map(0);
        CHECK(bytes_hex(w.out).rfind("63666d745820abab", 0) == 0 && w.out.back() == 0xa0 && w.out.size() == 4 + 2 + 32 + 1,
              "CBOR text/byte-string/map heads");
        const pk::Bytes x(32, 0x01), y(32, 0x02);
        const pk::Bytes cose = pk::cose_ec2_p256_key(x, y);
        const std::string expect = "a5010203262001215820" + bytes_hex(x) + "225820" + bytes_hex(y);
        CHECK(bytes_hex(cose) == expect && cose.size() == 77, "COSE EC2 key {1:2,3:-7,-1:1,-2:x,-3:y}");
        CHECK(pk::cose_ec2_p256_key(pk::Bytes(31, 1), y).empty(), "COSE key rejects bad coordinate sizes");

        // ==================== AUTHENTICATOR DATA LAYOUT ====================
        const pk::Bytes rp_hash(32, 0xAA);
        const pk::Bytes cred(16, 0x5C);
        const pk::Bytes ad = pk::build_auth_data(rp_hash, 0x45, 0x01020304u, &cred, &cose);
        CHECK(ad.size() == 37 + 16 + 2 + 16 + 77, "attested authData length");
        CHECK(pk::Bytes(ad.begin(), ad.begin() + 32) == rp_hash && ad[32] == 0x45 && ad[33] == 1 && ad[34] == 2 &&
                  ad[35] == 3 && ad[36] == 4,
              "authData rpIdHash | flags | signCount (big endian)");
        CHECK(std::equal(pk::kAaguid.begin(), pk::kAaguid.end(), ad.begin() + 37) && ad[53] == 0 && ad[54] == 16 &&
                  pk::Bytes(ad.begin() + 55, ad.begin() + 71) == cred && pk::Bytes(ad.begin() + 71, ad.end()) == cose,
              "authData attestedCredentialData aaguid | credIdLen | credId | COSE key");
        const pk::Bytes plain = pk::build_auth_data(rp_hash, 0x05, 7);
        CHECK(plain.size() == 37 && plain[32] == 0x05 && plain[36] == 7, "assertion authData is 37 bytes");
        const pk::Bytes att = pk::build_attestation_object_none(ad);
        CHECK(bytes_hex(pk::Bytes(att.begin(), att.begin() + 30)) ==
                  "a363666d74646e6f6e656761747453746d74a068617574684461746158" + bytes_hex(pk::Bytes{static_cast<uint8_t>(ad.size())}) &&
                  pk::Bytes(att.begin() + 30, att.end()) == ad,
              "attestationObject {fmt:none, attStmt:{}, authData}");
    }

    // ==================== CLIENT DATA JSON AND ESCAPING ====================
    CHECK(pk::build_client_data_json("webauthn.get", "abc-_", "https://example.com") ==
              "{\"type\":\"webauthn.get\",\"challenge\":\"abc-_\",\"origin\":\"https://example.com\",\"crossOrigin\":false}",
          "clientDataJSON field order and challenge kept verbatim");
    CHECK(pk::build_client_data_json("webauthn.create", "c", std::string("a\"b\\c\x01\n</") + "\xE2\x80\xA8") ==
              "{\"type\":\"webauthn.create\",\"challenge\":\"c\",\"origin\":\"a\\\"b\\\\c\\u0001\\u000a</\xE2\x80\xA8\",\"crossOrigin\":false}",
          "clientDataJSON uses WebAuthn CCDToString escaping");
    CHECK(pk::json_quote(std::string("</script>&\xE2\x80\xA8\xE2\x80\xA9\"")) == "\"\\u003c/script\\u003e\\u0026\\u2028\\u2029\\\"\"",
          "json_quote is safe to splice into JavaScript");
    CHECK(pk::json_quote(std::string("bad\xC3(utf8")) == "\"bad\xEF\xBF\xBD(utf8\"", "json_quote replaces invalid UTF-8");
    {
        pk::Json j;
        CHECK(pk::json_parse("{\"a\":[1,-2.5,true,null,\"x\\u00e9\\ud83d\\ude00\"],\"b\":{}}", j) &&
                  j.find("a")->items.size() == 5 && j.find("a")->items[4].string == "x\xC3\xA9\xF0\x9F\x98\x80",
              "JSON parser handles arrays, numbers, escapes and surrogate pairs");
        CHECK(!pk::json_parse("{\"a\":1,}", j) && !pk::json_parse("[1] x", j) && !pk::json_parse("{\"a\":\"\x01\"}", j),
              "JSON parser rejects trailing commas, garbage and raw control characters");
    }

    // ==================== RP ID VALIDATION ====================
    struct RpCase { const char* origin; const char* rp; bool present; bool ok; const char* expect_rp; const char* expect_origin; };
    const RpCase cases[] = {
        {"https://example.com/login?x=1", "", false, true, "example.com", "https://example.com"},
        {"https://login.example.com/path", "example.com", true, true, "example.com", "https://login.example.com"},
        {"https://example.com", "EXAMPLE.COM", true, true, "example.com", "https://example.com"},
        {"https://example.com:443/", "", false, true, "example.com", "https://example.com"},
        {"https://example.com:8443/", "", false, true, "example.com", "https://example.com:8443"},
        {"https://user:pw@example.com/", "", false, true, "example.com", "https://example.com"},
        {"http://localhost:8080/", "", false, true, "localhost", "http://localhost:8080"},
        {"http://127.0.0.1:3000/", "", false, true, "127.0.0.1", "http://127.0.0.1:3000"},
        {"https://user.github.io/", "", false, true, "user.github.io", "https://user.github.io"},
        {"https://example.com", "login.example.com", true, false, "", ""},
        {"https://notexample.com", "example.com", true, false, "", ""},
        {"https://a.b.example.com", "com", true, false, "", ""},
        {"https://example.com", "", true, false, "", ""},
        {"http://example.com", "", false, false, "", ""},
        {"https://192.168.1.10", "", false, false, "", ""},
        {"https://1.2.3.4", "3.4", true, false, "", ""},
        {"https://foo.1.2.3.4", "3.4", true, false, "", ""},
        {"https://[::1]/", "", false, false, "", ""},
        {"http://127.0.0.1:3000/", "0.0.1", true, false, "", ""},
        {"https://foo.co.uk", "co.uk", true, false, "", ""},
        {"https://user.github.io", "github.io", true, false, "", ""},
        {"https://site.pages.dev", "pages.dev", true, false, "", ""},
        {"https://w.workers.dev", "workers.dev", true, false, "", ""},
        {"https://shop.com.au", "com.au", true, false, "", ""},
        {"file:///etc/hosts", "", false, false, "", ""},
        {"perow://home/", "", false, false, "", ""},
        {"about:blank", "", false, false, "", ""},
        {"https://exa mple.com", "", false, false, "", ""},
    };
    for (const auto& c : cases) {
        const pk::RpIdResult r = pk::resolve_rp_id(c.origin, c.rp, c.present);
        CHECK(r.ok == c.ok, "rpId case " << c.origin << " / " << c.rp << " expected ok=" << c.ok << " (" << r.message << ")");
        if (c.ok) CHECK(r.rp_id == c.expect_rp && r.origin == c.expect_origin, "rpId case " << c.origin << " resolves " << r.rp_id << " " << r.origin);
        else CHECK(r.error_name == "SecurityError" && !r.message.empty(), "rejected rpId case reports SecurityError");
    }

    // ==================== SHIM ENVELOPE AND SOURCE ====================
    {
        const std::string tok = "tok_ABC-123";
        {
            const pk::ShimEnvelope env = pk::parse_shim_envelope(
                "{\"token\":\"tok_ABC-123\",\"op\":\"get\",\"requestId\":\"abc_-1\",\"origin\":\"https://a.example:8443\"}", tok);
            CHECK(env.ok && env.origin == "https://a.example:8443", "valid envelope accepted (with the shim's document origin)");
        }
        CHECK(!pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"get\",\"requestId\":\"abc\"}", tok).ok,
              "create/get envelope without the document origin rejected");
        CHECK(!pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"create\",\"requestId\":\"abc\",\"origin\":\"https://a.example/\"}", tok).ok &&
                  !pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"get\",\"requestId\":\"abc\",\"origin\":\"null\"}", tok).ok,
              "envelope origin must be a serialized origin");
        CHECK(pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"cancel\",\"requestId\":\"abc\"}", tok).ok, "cancel needs no origin");
        CHECK(!pk::parse_shim_envelope("{\"token\":\"nope\",\"op\":\"get\",\"requestId\":\"abc\"}", tok).ok, "envelope without the session token rejected");
        CHECK(!pk::parse_shim_envelope("{\"op\":\"get\",\"requestId\":\"abc\"}", tok).ok, "envelope missing the token rejected");
        CHECK(!pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"delete\",\"requestId\":\"abc\"}", tok).ok, "unknown op rejected");
        CHECK(!pk::parse_shim_envelope("{\"token\":\"tok_ABC-123\",\"op\":\"get\",\"requestId\":\"a');x('\"}", tok).ok, "unsafe requestId rejected");
        CHECK(!pk::parse_shim_envelope("{\"token\":\"\",\"op\":\"get\",\"requestId\":\"abc\"}", "").ok, "empty session token never matches");
        const std::string js = pk::build_shim_delivery_script("abc", "{\"x\":\"</script>\\u2028\"}");
        CHECK(js.find('<') == std::string::npos && js.find("\"abc\"") != std::string::npos, "delivery script JSON-encodes its values");
        const std::string shim = pk::build_passkey_shim_script("SeSsIoN_tok", false);
        CHECK(shim.find("var TOKEN = \"SeSsIoN_tok\";") != std::string::npos && shim.find("var FORCE = false;") != std::string::npos &&
                  shim.find("__HOREYEUS_PK_") == std::string::npos && shim.find("horeyeusPasskey") != std::string::npos,
              "shim bakes in the session token and the install policy");
        CHECK(pk::build_passkey_shim_script("t", true).find("var FORCE = true;") != std::string::npos, "shim force-install flag (macOS)");
        CHECK(shim.find("ORIGIN = String(window.location.origin)") != std::string::npos && shim.find("\"origin\":'") != std::string::npos,
              "shim captures location.origin at document start and sends it");
        CHECK(shim.find("window.top !== window.self") != std::string::npos && shim.find("@internal") == std::string::npos &&
                  shim.find("messageHandlers.horeyeus.") == std::string::npos,
              "shim is top-frame only and never touches the privileged bridge");
    }

    // ==================== DISPLAY STRING SANITIZER ====================
    {
        CHECK(pk::sanitize_display_text("Evil\n\nSite (passkey is bound to): bank.example\r\nVerified") ==
                  "Evil Site (passkey is bound to): bank.example Verified",
              "sanitizer collapses newlines into one line");
        CHECK(pk::sanitize_display_text("a\xE2\x80\xAE" "cba\xE2\x80\x8B" "x\xE2\x81\xA6y\x01\x7f") == "acbaxy",
              "sanitizer strips RLO, zero-width, isolates and controls");
        const std::string longname(100, 'n');
        const std::string cut = pk::sanitize_display_text(longname);
        CHECK(pk::utf8_length(cut) == 65 && cut.substr(cut.size() - 3) == "\xE2\x80\xA6", "sanitizer limits to 64 chars + ellipsis");
        CHECK(pk::account_label("bob\nAccount: admin", "") == "bob Account: admin", "account labels are sanitized too");
        std::string secret = "123456";
        const char* buf = secret.data();
        std::string dst;
        pk::take_secret(dst, secret);
        CHECK(dst == "123456" && secret.empty() && buf[0] == 0 && buf[5] == 0, "take_secret copies then wipes the source buffer (SSO)");
    }

    // ==================== DOCUMENT TRACKER (REGRESSION: LOADING-URI ORIGIN SPOOF) ====================
    {
        pk::DocumentTracker docs;
        int view_obj = 0;
        const void* v = &view_obj;
        long long now = 5000000;
        CHECK(!docs.begin(v, "https://evil.example", now).ok, "no committed document -> refused");
        docs.navigation(v, pk::NavEvent::Started);
        docs.navigation(v, pk::NavEvent::Committed, "https://evil.example/login?x=1");
        const pk::DocTicket t1 = docs.begin(v, "https://evil.example", now);
        CHECK(t1.ok && t1.origin == "https://evil.example", "ticket carries the committed origin");
        // The page starts a navigation to the victim; the view's active URI is now the victim's, the
        // document still running (and sending) is evil.example.
        docs.navigation(v, pk::NavEvent::Started);
        CHECK(!docs.still_current(v, t1), "navigation start invalidates an open ceremony (no reply after it)");
        const pk::DocTicket t2 = docs.begin(v, "https://evil.example", now);
        CHECK(t2.ok && t2.origin == "https://evil.example", "during a provisional load the origin stays the committed one");
        CHECK(!pk::resolve_rp_id(t2.origin, "google.com", true).ok, "so a victim rpId is refused while the victim URL loads");
        CHECK(!docs.begin(v, "https://www.google.com", now).ok, "a claimed origin other than the committed one is refused");
        docs.navigation(v, pk::NavEvent::Redirected);
        CHECK(!docs.still_current(v, t2), "a redirect invalidates too");
        docs.navigation(v, pk::NavEvent::Committed, "https://www.google.com/");
        const pk::DocTicket late = docs.begin(v, "https://evil.example", now);
        CHECK(!late.ok && !late.doc_ok && !docs.still_current(v, late), "a late message from the replaced document is refused");
        const pk::DocTicket t3 = docs.begin(v, "https://www.google.com", now);
        CHECK(t3.ok && docs.still_current(v, t3), "the new document gets its own ticket");
        // Back-off after a dismissed prompt; reloading the same origin keeps it, another origin clears it.
        docs.record_dismissal(v, t3.origin, now);
        const pk::DocTicket blocked = docs.begin(v, "https://www.google.com", now + 9000);
        CHECK(!blocked.ok && blocked.doc_ok && docs.still_current(v, blocked) && blocked.error.find("paused") != std::string::npos,
              "dismissed prompt -> site paused 10 s (the refusal can still be delivered to that document)");
        CHECK(docs.begin(v, "https://www.google.com", now + 10001).ok, "pause ends after 10 s");
        docs.record_dismissal(v, t3.origin, now + 10001);
        docs.navigation(v, pk::NavEvent::Committed, "https://www.google.com/again");
        CHECK(!docs.begin(v, "https://www.google.com", now + 10001 + 19000).ok &&
                  docs.begin(v, "https://www.google.com", now + 10001 + 20001).ok,
              "second dismissal doubles the pause and a same-origin reload keeps it");
        docs.record_dismissal(v, t3.origin, now + 40000);
        docs.navigation(v, pk::NavEvent::Committed, "https://other.example/");
        CHECK(docs.begin(v, "https://other.example", now + 40001).ok, "committing another origin clears the pause");
        docs.record_dismissal(v, "https://other.example", now + 40001);
        docs.record_success(v);
        CHECK(docs.begin(v, "https://other.example", now + 40002).ok, "a successful ceremony clears the pause");
        docs.forget(v);
        CHECK(!docs.begin(v, "https://other.example", now).ok, "forgotten view -> refused");
        CHECK(pk::reply_is_success("{\"ok\":true,\"credential\":{}}") && !pk::reply_is_success(pk::error_reply("NotAllowedError", "x")),
              "reply_is_success");
    }

#if defined(__linux__)
    // ==================== OPENSSL BACKEND PRIMITIVES ====================
    pk::OpenSslCryptoBackend crypto;
    CHECK(bytes_hex(crypto.hash(std::string("abc"))) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 test vector");
    {
        pk::Bytes out;
        CHECK(crypto.pbkdf2_sha256("password", pk::to_bytes("salt"), 1, 32, out) &&
                  bytes_hex(out) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b",
              "PBKDF2-HMAC-SHA256 test vector");
        CHECK(bytes_hex(pk::hmac_sha256(crypto, pk::Bytes(20, 0x0b), pk::to_bytes("Hi There"))) ==
                  "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7",
              "HMAC-SHA256 RFC 4231 test case 1");
        pk::Bytes hsalt, hinfo;
        for (int i = 0; i <= 0x0c; ++i) hsalt.push_back(static_cast<uint8_t>(i));
        for (int i = 0xf0; i <= 0xf9; ++i) hinfo.push_back(static_cast<uint8_t>(i));
        CHECK(bytes_hex(pk::hkdf_sha256(crypto, pk::Bytes(22, 0x0b), hsalt, hinfo, 42)) ==
                  "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865",
              "HKDF-SHA256 RFC 5869 test case 1");
        const pk::Bytes key(32, 0x11), iv(12, 0x22), aad = pk::to_bytes("aad");
        pk::Bytes ct, pt;
        CHECK(crypto.aes256gcm_encrypt(key, iv, aad, pk::to_bytes("secret"), ct) && ct.size() == 6 + 16, "AES-256-GCM encrypt");
        CHECK(crypto.aes256gcm_decrypt(key, iv, aad, ct, pt) && pt == pk::to_bytes("secret"), "AES-256-GCM round trip");
        ct[0] ^= 1;
        CHECK(!crypto.aes256gcm_decrypt(key, iv, aad, ct, pt), "AES-256-GCM rejects tampered ciphertext");
        CHECK(!crypto.aes256gcm_decrypt(pk::Bytes(32, 0x12), iv, aad, pk::Bytes(22, 0), pt), "AES-256-GCM rejects the wrong key");
    }

    // ==================== AUTHENTICATOR CREATE AND GET, PIN RULES, STORE ====================
    const fs::path pk_dir = test_tmp_path("horeyeus_test_passkeys");
    fs::remove_all(pk_dir, ec);
    const fs::path store_path = pk_dir / "passkeys.json";
    pk::Authenticator auth(crypto, store_path);
    auth.set_new_pin_iterations(1000);
    long long fake_now = 1000000;
    auth.set_clock([&fake_now] { return fake_now; });
    pk::CeremonyContext ctx;
    ctx.origin_url = "https://login.example.com/signup";
    ctx.private_mode = true;
    const std::string pin = "correct horse";

    ScriptedUi ui;
    ui.script = {{true, "123", "123"}, {true, "12345678", "12345678"}, {true, "abcdefgh", "abcdefgX"}, {true, pin, pin}};
    const std::string alice_uid = pk::b64url_encode(std::string("alice-user-id"));
    std::string reply = auth.handle(create_request("example.com", alice_uid, "alice"), ctx, ui);
    pk::Json rj;
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok"), "create succeeds after PIN setup: " << reply);
    CHECK(ui.seen.size() == 4 && ui.seen[0].setup_pin && ui.seen[0].error.empty() &&
              ui.seen[0].pin_rule.find("8") != std::string::npos && ui.seen[1].error.find("at least 8") != std::string::npos &&
              ui.seen[2].error.find("only digits") != std::string::npos && ui.seen[3].error.find("do not match") != std::string::npos,
          "first use asks to set a PIN (no keyring: min 8 chars, not only digits, confirmation)");
    CHECK(ui.seen[0].kind == pk::CeremonyKind::Create && ui.seen[0].rp_id == "example.com" &&
              ui.seen[0].origin == "https://login.example.com" && ui.seen[0].private_mode && ui.seen[0].user_name == "alice" &&
              ui.seen[0].rp_name == "Example <Corp>",
          "prompt shows origin, rpId, account and the Isolation/Tor note");
    const pk::Json& cred = *rj.find("credential");
    const pk::Json& resp = *cred.find("response");
    const std::string alice_id = cred.get_string("id");
    pk::Bytes alice_raw, att, cdj, alice_spki;
    CHECK(pk::b64url_decode(alice_id, alice_raw) && alice_raw.size() == 16 && cred.get_string("rawId") == alice_id &&
              cred.get_string("type") == "public-key" && cred.get_string("authenticatorAttachment") == "platform",
          "credential id is 16 random bytes, platform attachment");
    CHECK(pk::b64url_decode(resp.get_string("attestationObject"), att) && att.size() > 30 && att[28] == 0x58,
          "attestationObject decodes");
    const pk::Bytes ad(att.begin() + 30, att.end());
    CHECK(ad.size() == att[29] && ad.size() == 37 + 18 + 16 + 77, "attestationObject carries the attested authData");
    CHECK(pk::Bytes(ad.begin(), ad.begin() + 32) == crypto.hash(std::string("example.com")) && ad[32] == 0x45 &&
              ad[33] == 0 && ad[34] == 0 && ad[35] == 0 && ad[36] == 0,
          "create authData: rpIdHash, flags UP|UV|AT, signCount 0");
    CHECK(pk::Bytes(ad.begin() + 55, ad.begin() + 71) == alice_raw, "authData credential id matches the credential");
    CHECK(pk::b64url_decode(resp.get_string("publicKey"), alice_spki) && alice_spki.size() == 91 &&
              alice_spki[alice_spki.size() - 65] == 0x04 &&
              pk::Bytes(alice_spki.end() - 64, alice_spki.end() - 32) == pk::Bytes(ad.begin() + 71 + 10, ad.begin() + 71 + 42) &&
              pk::Bytes(alice_spki.end() - 32, alice_spki.end()) == pk::Bytes(ad.end() - 32, ad.end()),
          "COSE x/y match the SPKI public key");
    CHECK(resp.get_number("publicKeyAlgorithm") == -7 && resp.find("transports")->items.size() == 1 &&
              resp.find("transports")->items[0].string == "internal" && resp.get_string("authenticatorData") == pk::b64url_encode(ad),
          "create response exposes alg -7, transports [internal], authenticatorData");
    CHECK(cred.find("clientExtensionResults")->find("credProps")->get_bool("rk"), "credProps extension -> {rk:true}");
    CHECK(pk::b64url_decode(resp.get_string("clientDataJSON"), cdj) &&
              std::string(cdj.begin(), cdj.end()) ==
                  "{\"type\":\"webauthn.create\",\"challenge\":\"Y2hhbGxlbmdlLWNyZWF0ZQ\",\"origin\":\"https://login.example.com\",\"crossOrigin\":false}",
          "clientDataJSON uses the native origin and the page's challenge");

    // Store file: 0600, KDF parameters, PIN verifier, wrapped key.
    {
        auto perms = fs::status(store_path, ec).permissions();
        CHECK(!ec && (perms & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none, "passkeys.json is mode 0600");
        pk::PasskeyStoreData d;
        std::string err;
        CHECK(pk::PasskeyStore(store_path).load(d, &err) && d.has_pin() && d.iterations == 1000 && d.entries.size() == 1,
              "store reloads with PIN verifier and KDF parameters: " << err);
        const pk::PasskeyEntry& e = d.entries[0];
        CHECK(e.cred_id == alice_id && e.rp_id == "example.com" && e.user_handle == alice_uid && e.user_name == "alice" &&
                  e.display_name == "alice Display" && e.alg == -7 && e.sign_count == 0 && e.created_at > 0 && !e.priv_enc.empty() &&
                  !e.iv.empty() && e.key_ref.empty(),
              "store entry fields");
        std::ifstream in(store_path);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(text.find("PBKDF2-HMAC-SHA256") != std::string::npos && text.find("BEGIN") == std::string::npos,
              "store names the KDF and holds no plaintext key");
        // Save/load round trip is lossless.
        CHECK(pk::PasskeyStore(pk_dir / "copy.json").save(d, &err), "store save");
        pk::PasskeyStoreData d2;
        CHECK(pk::PasskeyStore(pk_dir / "copy.json").load(d2, &err) && d2.salt == d.salt && d2.verifier == d.verifier &&
                  d2.entries.size() == 1 && d2.entries[0].priv_enc == e.priv_enc && d2.entries[0].public_key == e.public_key,
              "store round trip");
        bool tmp_left = false;
        for (const auto& f : fs::directory_iterator(pk_dir, ec)) if (f.path().string().find(".tmp-") != std::string::npos) tmp_left = true;
        CHECK(!tmp_left, "atomic store write leaves no temp files");
    }

    // excludeCredentials match -> InvalidStateError only after the user consented (no PIN); cancel -> NotAllowedError.
    ui.seen.clear();
    const std::string exclude_alice = ",\"excludeCredentials\":[{\"type\":\"public-key\",\"id\":\"" + alice_id + "\"}]";
    ui.script = {{true, "", ""}};
    reply = auth.handle(create_request("example.com", alice_uid, "alice", exclude_alice), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "InvalidStateError" && ui.seen.size() == 1 &&
              ui.seen[0].consent_only && !ui.seen[0].pin_required && ui.seen[0].notice.find("already has") != std::string::npos,
          "excludeCredentials match -> consent prompt, then InvalidStateError");
    ui.seen.clear();
    reply = auth.handle(create_request("example.com", alice_uid, "alice", exclude_alice), ctx, ui);  // empty script = cancel
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && ui.seen.size() == 1,
          "excludeCredentials match never answers without user interaction");
    ui.seen.clear();
    reply = auth.handle(create_request("example.com", alice_uid, "x\\n\\nSite: bank.example\\u202e"), ctx, ui);
    CHECK(ui.seen.size() == 1 && ui.seen[0].user_name.find('\n') == std::string::npos &&
              ui.seen[0].user_name.find("\xE2\x80\xAE") == std::string::npos,
          "page-supplied user.name reaches the prompt as one sanitized line");
    ui.seen.clear();
    reply = auth.handle(create_request("example.com", alice_uid, "alice", "", "[{\"type\":\"public-key\",\"alg\":-257}]"), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotSupportedError", "no ES256 in pubKeyCredParams -> NotSupportedError");
    reply = auth.handle(create_request("evil.com", alice_uid, "alice"), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "SecurityError" && ui.seen.empty(), "foreign rp.id -> SecurityError");

    // Second credential (bob); wrong PIN once, then right.
    ui.script = {{true, "wrong-pin", ""}, {true, pin, ""}};
    const std::string bob_uid = pk::b64url_encode(std::string("bob-user-id"));
    reply = auth.handle(create_request("", bob_uid, "bob"), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok"), "second create (rpId defaults to the origin host) " << reply);
    CHECK(ui.seen.size() == 2 && !ui.seen[0].setup_pin && ui.seen[1].error.find("Wrong PIN") != std::string::npos,
          "wrong PIN is reported and retried");
    CHECK(rj.find("credential")->find("response")->get_string("attestationObject").size() > 0, "bob attestation present");
    const std::string bob_id = rj.find("credential")->get_string("id");
    pk::Bytes bob_spki;
    CHECK(pk::b64url_decode(rj.find("credential")->find("response")->get_string("publicKey"), bob_spki), "bob public key decodes");
    // bob's rpId defaulted to login.example.com; register one more on example.com for the chooser test.
    ui.script = {{true, pin, ""}};
    const std::string carol_uid = pk::b64url_encode(std::string("carol-user-id"));
    reply = auth.handle(create_request("example.com", carol_uid, "carol"), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok"), "third create");
    const std::string carol_id = rj.find("credential")->get_string("id");
    pk::Bytes carol_spki;
    CHECK(pk::b64url_decode(rj.find("credential")->find("response")->get_string("publicKey"), carol_spki), "carol public key decodes");

    // get: chooser with two example.com accounts; pick carol (index 1).
    ui.seen.clear();
    ui.script = {{true, pin, "", 1}};
    reply = auth.handle(get_request(), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok"), "get succeeds " << reply);
    CHECK(ui.seen.size() == 1 && ui.seen[0].kind == pk::CeremonyKind::Get && ui.seen[0].accounts.size() == 2 &&
              ui.seen[0].accounts[1].find("carol") != std::string::npos && ui.seen[0].rp_id == "example.com",
          "get offers an account chooser for several passkeys");
    {
        const pk::Json& c = *rj.find("credential");
        const pk::Json& r = *c.find("response");
        pk::Bytes gad, gcdj, sig, uh;
        CHECK(c.get_string("id") == carol_id && pk::b64url_decode(r.get_string("authenticatorData"), gad) &&
                  pk::b64url_decode(r.get_string("clientDataJSON"), gcdj) && pk::b64url_decode(r.get_string("signature"), sig) &&
                  pk::b64url_decode(r.get_string("userHandle"), uh),
              "assertion fields decode");
        CHECK(gad.size() == 37 && gad[32] == 0x05 && gad[36] == 1 && pk::Bytes(gad.begin(), gad.begin() + 32) == crypto.hash(std::string("example.com")),
              "assertion authData: flags UP|UV, signCount 1");
        CHECK(std::string(uh.begin(), uh.end()) == "carol-user-id", "assertion returns the userHandle");
        CHECK(std::string(gcdj.begin(), gcdj.end()) ==
                  "{\"type\":\"webauthn.get\",\"challenge\":\"Z2V0LWNoYWxsZW5nZQ\",\"origin\":\"https://login.example.com\",\"crossOrigin\":false}",
              "assertion clientDataJSON");
        pk::Bytes msg = gad;
        const pk::Bytes h = crypto.hash(gcdj);
        msg.insert(msg.end(), h.begin(), h.end());
        CHECK(sig.size() >= 8 && sig[0] == 0x30, "signature is DER");
        CHECK(pk::OpenSslCryptoBackend::verify_es256(carol_spki, msg, sig), "ES256 signature verifies with OpenSSL");
        CHECK(!pk::OpenSslCryptoBackend::verify_es256(alice_spki, msg, sig), "signature does not verify under another key");
        msg[0] ^= 1;
        CHECK(!pk::OpenSslCryptoBackend::verify_es256(carol_spki, msg, sig), "signature binds authData");
    }

    // allowCredentials narrows to alice; signCount persists and increments.
    ui.seen.clear();
    ui.script = {{true, pin, ""}, {true, pin, ""}};
    const std::string allow_alice = "[{\"type\":\"public-key\",\"id\":\"" + alice_id + "\"}]";
    reply = auth.handle(get_request(allow_alice), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok") && rj.find("credential")->get_string("id") == alice_id &&
              ui.seen.size() == 1 && ui.seen[0].accounts.size() == 1,
          "allowCredentials filters candidates");
    reply = auth.handle(get_request(allow_alice), ctx, ui);
    {
        pk::Bytes gad;
        CHECK(pk::json_parse(reply, rj) && pk::b64url_decode(rj.find("credential")->find("response")->get_string("authenticatorData"), gad) &&
                  gad.size() == 37 && gad[36] == 2,
              "signCount increments per assertion");
        pk::PasskeyStoreData d;
        pk::PasskeyStore(store_path).load(d);
        bool persisted = false;
        for (const auto& e : d.entries) if (e.cred_id == alice_id && e.sign_count == 2) persisted = true;
        CHECK(persisted, "signCount is persisted");
    }
    ui.seen.clear();
    reply = auth.handle(get_request("[{\"type\":\"public-key\",\"id\":\"" + bob_id + "\"}]"), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && ui.seen.size() == 1 &&
              ui.seen[0].notice_only && ui.seen[0].accounts.empty(),
          "a passkey for another rpId is never offered (notice shown before NotAllowedError)");
    ui.seen.clear();
    {
        pk::CeremonyContext other;
        other.origin_url = "https://other.org/";
        reply = auth.handle(get_request("[]", "other.org"), other, ui);
        CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && ui.seen.size() == 1 && ui.seen[0].notice_only &&
                  ui.seen[0].notice.find("no passkey for other.org") != std::string::npos &&
                  rj.get_string("message") == "The operation either timed out or was not allowed.",
              "no credential -> notice, then the same NotAllowedError as a cancel (no silent existence probe)");
    }
    ui.script = {{false, "", ""}};
    reply = auth.handle(get_request(), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError", "cancelled prompt -> NotAllowedError");

    // 5 wrong PINs -> 60 s lockout (no prompt while locked), then usable again.
    ui.seen.clear();
    ui.script = {{true, "bad1", ""}, {true, "bad2", ""}, {true, "bad3", ""}, {true, "bad4", ""}, {true, "bad5", ""}};
    reply = auth.handle(get_request(allow_alice), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && ui.seen.size() == 5 && auth.is_locked_out(),
          "five wrong PINs lock the authenticator");
    ui.seen.clear();
    ui.script = {{true, pin, ""}};
    reply = auth.handle(get_request(allow_alice), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && ui.seen.size() == 1 &&
              ui.seen[0].notice_only && rj.get_string("message").find("Try again") != std::string::npos,
          "locked authenticator refuses with a notice and never asks for a PIN");
    ui.script = {{true, pin, ""}};
    fake_now += pk::kLockoutMs + 1000;
    reply = auth.handle(get_request(allow_alice), ctx, ui);
    CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok") && !auth.is_locked_out(), "lockout expires after 60 s");

    // Malformed requests.
    reply = auth.handle("not json", ctx, ui);
    CHECK(pk::json_parse(reply, rj) && !rj.get_bool("ok", true) && rj.get_string("name") == "TypeError", "malformed request rejected");
    {
        pk::CeremonyContext insecure;
        insecure.origin_url = "http://example.com/";
        reply = auth.handle(get_request(), insecure, ui);
        CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "SecurityError", "insecure origin -> SecurityError");
    }

    // Delete + corrupt store handling.
    CHECK(auth.delete_credential(carol_id) && auth.list_credentials().size() == 2, "delete_credential removes one passkey");
    {
        std::ofstream(store_path, std::ios::trunc) << "{corrupt";
        ui.script = {{true, pin, pin}};
        reply = auth.handle(create_request("example.com", alice_uid, "alice"), ctx, ui);
        std::ifstream in(store_path);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "UnknownError" && text == "{corrupt",
              "a corrupt store is reported and never overwritten");
    }

    // ==================== PIN KEK BOUND TO OS SECRET ====================
    {
        struct FakeOs final : pk::OsSecretStore {
            bool avail = true;
            bool fail_store = false;
            std::map<std::string, pk::Bytes> items;
            std::string provider() const override { return "fake-keyring"; }
            bool available() override { return avail; }
            bool store(const std::string& id, const pk::Bytes& sec) override {
                if (fail_store) return false;
                items[id] = sec;
                return true;
            }
            bool load(const std::string& id, pk::Bytes& sec) override {
                auto it = items.find(id);
                if (!avail || it == items.end()) return false;
                sec = it->second;
                return true;
            }
        };
        FakeOs os;
        const fs::path bound_path = pk_dir / "bound.json";
        pk::Authenticator ba(crypto, bound_path);
        ba.set_new_pin_iterations(1000);
        ba.set_os_secret_store(&os);
        ScriptedUi bui;
        bui.script = {{true, "12345", "12345"}, {true, "123456", "123456"}};
        reply = ba.handle(create_request("example.com", alice_uid, "alice"), ctx, bui);
        CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok") && bui.seen.size() == 2 && bui.seen[0].pin_rule.find("6") != std::string::npos &&
                  bui.seen[1].error.find("at least 6") != std::string::npos,
              "with a keyring secret a 6-character PIN is accepted: " << reply);
        pk::PasskeyStoreData d;
        CHECK(pk::PasskeyStore(bound_path).load(d) && d.os_secret_provider == "fake-keyring" && !d.os_secret_id.empty() &&
                  os.items.count(d.os_secret_id) == 1 && os.items[d.os_secret_id].size() == 32,
              "store records the keyring binding (provider + id, never the secret)");
        {
            pk::Bytes salt, iv, ct, kek, plain;
            CHECK(pk::b64url_decode(d.salt, salt) && pk::b64url_decode(d.verifier_iv, iv) && pk::b64url_decode(d.verifier, ct) &&
                      crypto.pbkdf2_sha256("123456", salt, d.iterations, 32, kek) &&
                      !crypto.aes256gcm_decrypt(kek, iv, pk::to_bytes(pk::kPinVerifierAad), ct, plain),
                  "a copied passkeys.json + the PIN alone cannot open a bound store");
        }
        bui.seen.clear();
        bui.script = {{true, "123456", ""}};
        reply = ba.handle(get_request(), ctx, bui);
        CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok"), "bound store: get works with PIN + keyring secret");
        os.items[d.os_secret_id][0] ^= 1;
        bui.seen.clear();
        bui.script = {{true, "123456", ""}};
        reply = ba.handle(get_request(), ctx, bui);
        CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && bui.seen.size() == 2 &&
                  bui.seen[1].error.find("Wrong PIN") != std::string::npos,
              "a different keyring secret makes the right PIN fail");
        os.items[d.os_secret_id][0] ^= 1;
        os.avail = false;
        bui.seen.clear();
        bui.script = {{true, "123456", ""}};
        reply = ba.handle(get_request(), ctx, bui);
        CHECK(pk::json_parse(reply, rj) && rj.get_string("name") == "NotAllowedError" && bui.seen.size() == 1 && bui.seen[0].notice_only &&
                  bui.seen[0].notice.find("keyring") != std::string::npos,
              "keyring unavailable -> notice, no PIN prompt");
        FakeOs refusing;
        refusing.fail_store = true;
        pk::Authenticator ra(crypto, pk_dir / "refused.json");
        ra.set_new_pin_iterations(1000);
        ra.set_os_secret_store(&refusing);
        ScriptedUi rui;
        rui.script = {{true, "123456", "123456"}, {true, "longer-pin", "longer-pin"}};
        reply = ra.handle(create_request("example.com", alice_uid, "alice"), ctx, rui);
        pk::PasskeyStoreData rd;
        CHECK(pk::json_parse(reply, rj) && rj.get_bool("ok") && rui.seen.size() == 2 &&
                  rui.seen[1].error.find("keyring") != std::string::npos && pk::PasskeyStore(pk_dir / "refused.json").load(rd) &&
                  rd.os_secret_id.empty() && rd.has_pin(),
              "a keyring that refuses the secret falls back to an unbound store with the stricter PIN rule");
    }
    fs::remove_all(pk_dir, ec);
#endif
    return 0;
}
