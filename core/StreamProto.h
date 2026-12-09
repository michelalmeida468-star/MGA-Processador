// Protocolos de envio para servidores de streaming (somente texto/regras; o socket fica no aplicativo).
//  0 = Icecast 2 (PUT, versao 2.4+)   1 = Icecast legado (SOURCE)   2 = SHOUTcast v1 (porta de fonte = porta + 1)
#pragma once
#include <string>

namespace opx
{
struct StreamConfig
{
    int server = 0; std::string host = "localhost"; int port = 8000; std::string mount = "/stream";
    std::string user = "source", password, name = "OptiPCx Studio", genre = "Various", url, description; bool isPublic = false;
    int bitrateKbps = 128, sampleRate = 44100, channels = 2; std::string contentType = "audio/mpeg";
};

inline std::string base64 (const std::string& in)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o; size_t i = 0;
    for (; i + 2 < in.size(); i += 3)
    { const unsigned v = ((unsigned char) in[i] << 16) | ((unsigned char) in[i + 1] << 8) | (unsigned char) in[i + 2]; o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63]; }
    if (i + 1 == in.size()) { const unsigned v = (unsigned char) in[i] << 16; o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += "=="; }
    else if (i + 2 == in.size()) { const unsigned v = ((unsigned char) in[i] << 16) | ((unsigned char) in[i + 1] << 8); o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '='; }
    return o;
}
inline std::string urlEncode (const std::string& s)
{
    static const char* hex = "0123456789ABCDEF"; std::string o;
    for (unsigned char c : s) { if (isalnum (c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char) c; else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; } }
    return o;
}
inline std::string normalizeMount (const std::string& m) { return m.empty() ? "/stream" : (m[0] == '/' ? m : "/" + m); }
inline int connectPort (const StreamConfig& c) { return c.server == 2 ? c.port + 1 : c.port; }

// primeira mensagem enviada ao servidor apos conectar
inline std::string handshake (const StreamConfig& c)
{
    const std::string pub = c.isPublic ? "1" : "0", br = std::to_string (c.bitrateKbps);
    if (c.server == 2) return c.password + "\r\n";
    std::string r = (c.server == 0 ? "PUT " : "SOURCE ") + normalizeMount (c.mount) + (c.server == 0 ? " HTTP/1.1\r\n" : " HTTP/1.0\r\n");
    r += "Host: " + c.host + ":" + std::to_string (c.port) + "\r\n";
    r += "Authorization: Basic " + base64 (c.user + ":" + c.password) + "\r\n";
    r += "User-Agent: OptiPCxStudio/1.0\r\nContent-Type: " + c.contentType + "\r\n";
    r += "ice-name: " + c.name + "\r\nice-genre: " + c.genre + "\r\nice-url: " + c.url + "\r\nice-description: " + c.description + "\r\n";
    r += "ice-public: " + pub + "\r\nice-bitrate: " + br + "\r\n";
    r += "ice-audio-info: ice-samplerate=" + std::to_string (c.sampleRate) + ";ice-bitrate=" + br + ";ice-channels=" + std::to_string (c.channels) + "\r\n";
    if (c.server == 0) r += "Expect: 100-continue\r\n";
    return r + "\r\n";
}
// SHOUTcast v1: depois de receber "OK2", envia os cabecalhos ICY
inline std::string shoutcastHeaders (const StreamConfig& c)
{
    return "icy-name:" + c.name + "\r\nicy-genre:" + c.genre + "\r\nicy-url:" + c.url + "\r\nicy-pub:" + (c.isPublic ? "1" : "0") +
           "\r\nicy-br:" + std::to_string (c.bitrateKbps) + "\r\ncontent-type:" + c.contentType + "\r\n\r\n";
}
inline bool handshakeAccepted (const std::string& resp, int server)
{
    if (server == 2) return resp.rfind ("OK", 0) == 0;
    return resp.find (" 200") != std::string::npos || resp.find (" 100") != std::string::npos;
}
inline std::string describeRejection (const std::string& resp)
{
    if (resp.find (" 401") != std::string::npos || resp.find ("invalid password") != std::string::npos) return "senha ou usuario recusados (401)";
    if (resp.find (" 403") != std::string::npos) return "mountpoint em uso ou acesso negado (403)";
    if (resp.find (" 404") != std::string::npos) return "mountpoint nao encontrado (404)";
    if (resp.empty()) return "o servidor nao respondeu";
    return "resposta inesperada: " + resp.substr (0, 60);
}
// atualizacao de titulo (Icecast: /admin/metadata; SHOUTcast v1: /admin.cgi)
inline std::string metadataPath (const StreamConfig& c, const std::string& title)
{
    if (c.server == 2) return "/admin.cgi?pass=" + urlEncode (c.password) + "&mode=updinfo&song=" + urlEncode (title);
    return "/admin/metadata?mount=" + urlEncode (normalizeMount (c.mount)) + "&mode=updinfo&song=" + urlEncode (title);
}
}
