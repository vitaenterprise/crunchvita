// Lector del manifiesto, con uno inventado que tiene la forma del de Crunchyroll.
#include <cstdio>

#include "../src/api/mpd.h"

static int fallos = 0;
#define COMPRUEBA(c) \
    do { if (!(c)) { fallos++; fprintf(stderr, "FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
    std::string b, e;
    COMPRUEBA(cv::base64("aG9 sYQ==\n", b) && b == "hola");
    COMPRUEBA(!cv::base64("aG*", b) && !cv::base64("", b) && !cv::base64("aG9=sYQ", b));

    auto rep = [](const char* atributos, const char* url) {
        return std::string("<Representation ") + atributos + "><BaseURL>" + url + "</BaseURL><SegmentBase indexRange=\"1814-6525\">"
               "<Initialization range=\"0-1813\"/></SegmentBase></Representation>";
    };
    const std::string xml = "<?xml version=\"1.0\"?><!-- <Representation> --><MPD><Period>"
        "<AdaptationSet contentType=\"video\" mimeType=\"video/mp4\" maxWidth=\"1920\">"
        "<ContentProtection schemeIdUri=\"urn:mpeg:dash:mp4protection:2011\" value=\"cenc\"/>"
        "<ContentProtection schemeIdUri=\"urn:uuid:9a04f079-9840-4286-ab92-e65be0885f95\"><cenc:pssh>bm8=</cenc:pssh>bm8=<mspr:pro>AA==</mspr:pro></ContentProtection>"
        "<ContentProtection schemeIdUri=\"urn:uuid:EDEF8BA9-79d6-4ace-a3c8-27dcd51d21ed\"><cenc:pssh xmlns:cenc=\"x\">aG9sYQ==</cenc:pssh>otro</ContentProtection>" +
        rep("bandwidth=\"1147728\" width=\"1280\" height=\"720\" codecs=\"avc1.64001F\"", "https://e/720?a=1&amp;b=2") +
        rep("bandwidth=\"735067\" width=\"854\" height=\"480\" codecs=\"avc1.64001E\"", "https://e/480") +
        rep("bandwidth=\"428211\" width=\"640\" height=\"360\" codecs=\"avc1.64001E\"", "https://e/360") +
        "</AdaptationSet><AdaptationSet contentType=\"audio\" codecs=\"mp4a.40.2\">" + rep("bandwidth=\"199000\"", "https://e/a") +
        "</AdaptationSet></Period></MPD>";
    cv::Manifiesto m;
    COMPRUEBA(cv::lee_mpd(xml, m, &e) && m.pistas.size() == 4 && m.pssh == "hola");
    COMPRUEBA(m.video(480) && m.video(480)->alto == 480 && m.video(480)->ancho == 854 && m.video(480)->finIndice == 6525);
    COMPRUEBA(m.video(720)->url == "https://e/720?a=1&b=2" && m.video(100)->alto == 360 && m.video(575)->alto == 480);
    COMPRUEBA(m.audio() && m.audio()->url == "https://e/a" && m.audio()->bps == 199000);
    COMPRUEBA(!cv::lee_mpd("<MPD></MPD>", m, &e) && !cv::lee_mpd("", m, &e) && !m.video(480) && !m.audio());
    for (size_t n = 0; n < xml.size(); n++) cv::lee_mpd(xml.substr(0, n), m, &e);  // cortado en cualquier sitio: sin salirse
    printf(fallos ? "mpd: %d fallos\n" : "mpd: bien\n", fallos);
    return fallos != 0;
}
