#include "textos.h"

#include <atomic>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace cv {

namespace {
struct Texto { const char *es, *en, *pt; };
const Texto kTextos[] = {
    // Secciones y botones
    {"Inicio", "Home", "Início"},
    {"Buscar", "Search", "Buscar"},
    {"Mi lista", "My list", "Minha lista"},
    {"Ajustes", "Settings", "Ajustes"},
    {"Sección", "Section", "Seção"},
    {"Cancelar", "Cancel", "Cancelar"},
    {"Elegir", "Select", "Escolher"},
    {"Volver", "Back", "Voltar"},
    {"Reintentar", "Retry", "Tentar de novo"},
    {"Actualizar", "Refresh", "Atualizar"},
    {"Abrir", "Open", "Abrir"},
    {"Cerrar", "Close", "Fechar"},
    {"Aplicar", "Apply", "Aplicar"},
    {"Ficha", "Details", "Detalhes"},
    {"Ver", "Watch", "Assistir"},
    {"Ver ", "Watch ", "Assistir "},
    {"Continuar ", "Resume ", "Continuar "},
    {"Cambiar", "Change", "Alterar"},
    {"Borrar", "Delete", "Apagar"},
    {"Pulsar", "Press", "Pressionar"},
    {"Cargando...", "Loading...", "Carregando..."},
    // Entrada
    {"Escanéalo", "Scan it", "Escaneie"},
    {"con el móvil", "with your phone", "com o celular"},
    {"O entra desde un navegador en", "Or open this in a browser", "Ou abra em um navegador"},
    {"y escribe este código", "and enter this code", "e digite este código"},
    {"Caduca en", "Expires in", "Expira em"},
    {"Pidiendo un código nuevo...", "Getting a new code...", "Pedindo um código novo..."},
    {"Conectando...", "Connecting...", "Conectando..."},
    // Perfiles
    {"Cargando los perfiles...", "Loading profiles...", "Carregando os perfis..."},
    {"¿Quién está viendo?", "Who's watching?", "Quem está assistindo?"},
    {"Usar siempre este perfil", "Always use this profile", "Usar sempre este perfil"},
    {"Preguntar cada vez", "Ask every time", "Perguntar sempre"},
    {"Usar siempre", "Always use", "Usar sempre"},
    {"Comprobando...", "Checking...", "Verificando..."},
    {"Escribe tu PIN", "Enter your PIN", "Digite seu PIN"},
    {"Lo comprueba Crunchyroll y no se guarda", "Checked by Crunchyroll and never stored", "A Crunchyroll verifica e ele não é salvo"},
    {"PIN incorrecto", "Wrong PIN", "PIN incorreto"},
    // Inicio, buscar y lista
    {"Buscando por dónde ibas...", "Finding where you left off...", "Procurando onde você parou..."},
    {"No hay ningún episodio a medias", "No episode in progress", "Nenhum episódio em andamento"},
    {"Busca una serie", "Search for a series", "Busque uma série"},
    {"Lo más visto", "Most watched", "Mais assistidos"},
    {"Resultados", "Results", "Resultados"},
    {"Sin resultados", "No results", "Sem resultados"},
    {"Prueba con otro título, también en inglés o en japonés.", "Try another title, in English or Japanese too.", "Tente outro título, também em inglês ou japonês."},
    {"Tu lista está vacía", "Your list is empty", "Sua lista está vazia"},
    {"Añade series desde su ficha y las tendrás aquí.", "Add series from their details page and they'll show up here.", "Adicione séries na página de detalhes e elas aparecerão aqui."},
    {"Queda 1 minuto", "1 minute left", "Falta 1 minuto"},
    {"Quedan %d minutos", "%d minutes left", "Faltam %d minutos"},
    {"%d minutos", "%d minutes", "%d minutos"},
    // Teclado
    {"Espacio", "Space", "Espaço"},
    {"Letras", "Letters", "Letras"},
    {"Signos", "Symbols", "Símbolos"},
    {"Escribir", "Type", "Digitar"},
    {"Escribe y aquí saldrán las series que coincidan", "Start typing and matching series will show up here", "Digite e as séries encontradas aparecerão aqui"},
    {"Ninguna serie coincide", "No matching series", "Nenhuma série encontrada"},
    {"Escribe algo para buscar", "Type something to search", "Digite algo para buscar"},
    // Ficha
    {"T%s", "S%s", "T%s"},
    {"T%s E%s", "S%s E%s", "T%s E%s"},
    {"%d temporadas", "%d seasons", "%d temporadas"},
    {"1 episodio", "1 episode", "1 episódio"},
    {"%d episodios", "%d episodes", "%d episódios"},
    {"Visto", "Watched", "Visto"},
    {"VISTO", "WATCHED", "VISTO"},
    {"EPISODIO ", "EPISODE ", "EPISÓDIO "},
    {"Temporadas", "Seasons", "Temporadas"},
    {"Añadida a tu lista", "Added to your list", "Adicionada à sua lista"},
    {"Quitada de tu lista", "Removed from your list", "Removida da sua lista"},
    // Ajustes
    {"Perfil", "Profile", "Perfil"},
    {"Preguntar el perfil al abrir", "Ask for profile on start", "Perguntar o perfil ao abrir"},
    {"Sí", "Yes", "Sim"},
    {"No", "No", "Não"},
    {"Idioma", "Language", "Idioma"},
    {"Automático", "Automatic", "Automático"},
    {"Audio", "Audio", "Áudio"},
    {"Subtítulos", "Subtitles", "Legendas"},
    {"Seguir con el episodio siguiente", "Autoplay next episode", "Continuar com o próximo episódio"},
    {"Saltar solos los openings y endings", "Skip openings and endings automatically", "Pular aberturas e encerramentos"},
    {"Preparar el vídeo desde la ficha", "Preload video on details page", "Preparar o vídeo nos detalhes"},
    {"Cerrar la sesión de esta consola", "Sign out on this console", "Sair da conta neste console"},
    {"¿Cerrar la sesión?", "Sign out?", "Sair da conta?"},
    {"Para volver a entrar harán falta un código nuevo y elegir perfil.", "To sign in again you'll need a new code and to pick a profile.", "Para entrar de novo será preciso um código novo e escolher o perfil."},
    {"Cerrar sesión", "Sign out", "Sair"},
    {"app no oficial, sin relación con Crunchyroll", "unofficial app, not affiliated with Crunchyroll", "app não oficial, sem relação com a Crunchyroll"},
    // Idiomas
    {"Japonés", "Japanese", "Japonês"},
    {"Español (Latinoamérica)", "Spanish (Latin America)", "Espanhol (América Latina)"},
    {"Español (España)", "Spanish (Spain)", "Espanhol (Espanha)"},
    {"Inglés", "English", "Inglês"},
    {"Portugués (Brasil)", "Portuguese (Brazil)", "Português (Brasil)"},
    {"Portugués (Portugal)", "Portuguese (Portugal)", "Português (Portugal)"},
    {"Francés", "French", "Francês"},
    {"Alemán", "German", "Alemão"},
    {"Italiano", "Italian", "Italiano"},
    {"Ruso", "Russian", "Russo"},
    {"Árabe", "Arabic", "Árabe"},
    {"Hindi", "Hindi", "Hindi"},
    {"Tamil", "Tamil", "Tâmil"},
    {"Telugu", "Telugu", "Telugu"},
    {"Coreano", "Korean", "Coreano"},
    {"Chino", "Chinese", "Chinês"},
    {"Chino (Taiwán)", "Chinese (Taiwan)", "Chinês (Taiwan)"},
    {"Cantonés", "Cantonese", "Cantonês"},
    {"Indonesio", "Indonesian", "Indonésio"},
    {"Malayo", "Malay", "Malaio"},
    {"Tailandés", "Thai", "Tailandês"},
    {"Vietnamita", "Vietnamese", "Vietnamita"},
    {"Filipino", "Filipino", "Filipino"},
    {"Turco", "Turkish", "Turco"},
    {"Polaco", "Polish", "Polonês"},
    {"Catalán", "Catalan", "Catalão"},
    {"Sin subtítulos", "No subtitles", "Sem legendas"},
    // Reproductor
    {"Opening", "Opening", "Abertura"},
    {"Resumen", "Recap", "Resumo"},
    {"Ending", "Ending", "Encerramento"},
    {"Adelanto", "Preview", "Prévia"},
    {"%s: saltado", "%s skipped", "%s: pulado"},
    {"Saltar opening", "Skip opening", "Pular abertura"},
    {"Saltar resumen", "Skip recap", "Pular resumo"},
    {"Saltar ending", "Skip ending", "Pular encerramento"},
    {"Saltar adelanto", "Skip preview", "Pular prévia"},
    {"Siguiente", "Next", "Próximo"},
    {"Siguiente en %d", "Next in %d", "Próximo em %d"},
    {"Siguiente episodio", "Next episode", "Próximo episódio"},
    {"Audio y subtítulos", "Audio & subtitles", "Áudio e legendas"},
    {"Sin subtítulos en %s. Con SELECT puedes elegir otros", "No subtitles in %s. Press SELECT to pick others", "Sem legendas em %s. Com SELECT você escolhe outras"},
    {"Este episodio no está en %s", "This episode is not available in %s", "Este episódio não está em %s"},
    {"Abriendo el episodio...", "Opening the episode...", "Abrindo o episódio..."},
    {"Pidiendo permiso para reproducir...", "Requesting permission to play...", "Pedindo permissão para reproduzir..."},
    // Fallos
    {"Entrar de nuevo", "Sign in again", "Entrar de novo"},
    {"Falta preparar la consola", "Your console needs setup", "Falta preparar o console"},
    {"Cierra CrunchVita y ábrela otra vez: te dirá lo que falta.", "Close CrunchVita and open it again: it will tell you what is missing.", "Feche o CrunchVita e abra de novo: ele dirá o que falta."},
    {"No se pudo guardar", "Could not save", "Não foi possível salvar"},
    {"Puede que la tarjeta de memoria esté llena. Borra algo y prueba otra vez.", "The memory card may be full. Delete something and try again.", "O cartão de memória pode estar cheio. Apague algo e tente de novo."},
    {"No se pudo guardar. ¿Está llena la tarjeta?", "Could not save. Is the memory card full?", "Não foi possível salvar. O cartão está cheio?"},
    {"La sesión ha caducado", "Your session has expired", "A sessão expirou"},
    {"Crunchyroll ya no reconoce esta consola. Entra de nuevo con un código.", "Crunchyroll no longer recognizes this console. Sign in again with a code.", "A Crunchyroll não reconhece mais este console. Entre de novo com um código."},
    {"Vuelve a elegir tu perfil", "Pick your profile again", "Escolha seu perfil de novo"},
    {"Toca tu foto, arriba a la derecha, o entra en Ajustes y Perfil.", "Tap your picture at the top right, or go to Settings and Profile.", "Toque na sua foto, no canto superior direito, ou vá em Ajustes e Perfil."},
    {"Sin conexión", "No connection", "Sem conexão"},
    {"Enciende el wifi, pulsa el botón PS y vuelve a la app: la Vita no se conecta mientras hay una abierta.", "Turn Wi-Fi on, press the PS button and come back: the Vita does not connect while an app is open.", "Ligue o Wi-Fi, aperte o botão PS e volte ao app: o Vita não se conecta com um app aberto."},
    {"No se pudo asegurar la conexión", "Could not secure the connection", "Não foi possível proteger a conexão"},
    {"Revisa que la fecha y la hora de la consola sean correctas. También pasa si el wifi pide entrar en una página.", "Check that the console's date and time are right. It also happens if the Wi-Fi has a sign-in page.", "Confira se a data e a hora do console estão certas. Também acontece se o Wi-Fi pede login em uma página."},
    {"El wifi no tiene internet", "The Wi-Fi has no internet", "O Wi-Fi está sem internet"},
    {"La consola está conectada al wifi, pero no llega a Crunchyroll. Revisa el router.", "The console is on Wi-Fi but cannot reach Crunchyroll. Check your router.", "O console está no Wi-Fi, mas não chega à Crunchyroll. Verifique o roteador."},
    {"Hay demasiados aparatos viendo a la vez", "Too many devices are watching", "Há aparelhos demais assistindo"},
    {"Cierra Crunchyroll en otro aparato y prueba otra vez en un momento.", "Close Crunchyroll on another device and try again in a moment.", "Feche a Crunchyroll em outro aparelho e tente de novo em instantes."},
    {"Demasiadas peticiones", "Too many requests", "Pedidos demais"},
    {"Crunchyroll ha limitado tu conexión por un rato. Prueba en unos minutos.", "Crunchyroll has limited your connection for a while. Try again in a few minutes.", "A Crunchyroll limitou sua conexão por um tempo. Tente em alguns minutos."},
    {"Crunchyroll desconfía de esta conexión", "Crunchyroll does not trust this connection", "A Crunchyroll desconfia desta conexão"},
    {"Suele pasarse solo en unos minutos.", "It usually clears up in a few minutes.", "Costuma passar sozinho em alguns minutos."},
    {"Crunchyroll tiene problemas", "Crunchyroll is having problems", "A Crunchyroll está com problemas"},
    {"No es cosa de tu consola. Prueba en unos minutos.", "It's not your console. Try again in a few minutes.", "Não é o seu console. Tente em alguns minutos."},
    {"Solo para cuentas Premium", "Premium accounts only", "Só para contas Premium"},
    {"Tu plan de Crunchyroll no incluye este episodio.", "Your Crunchyroll plan does not include this episode.", "Seu plano da Crunchyroll não inclui este episódio."},
    {"No disponible en tu región", "Not available in your region", "Não disponível na sua região"},
    {"Crunchyroll no lo ofrece desde aquí.", "Crunchyroll does not offer it here.", "A Crunchyroll não oferece isto aqui."},
    {"La conexión se cortó", "The connection was lost", "A conexão caiu"},
    {"El wifi va lento o se perdió un momento. Prueba otra vez, más cerca del router si puedes.", "The Wi-Fi is slow or dropped for a moment. Try again, closer to the router if you can.", "O Wi-Fi está lento ou caiu por um momento. Tente de novo, mais perto do roteador se puder."},
    {"El código caducó", "The code expired", "O código expirou"},
    {"Prueba otra vez y saldrá uno nuevo.", "Try again to get a new one.", "Tente de novo para receber outro."},
    {"Crunchyroll rechazó la petición", "Crunchyroll rejected the request", "A Crunchyroll recusou o pedido"},
    {"Crunchyroll respondió algo inesperado", "Crunchyroll sent something unexpected", "A Crunchyroll respondeu algo inesperado"},
    {"Prueba otra vez. Si pasa siempre, puede que CrunchVita necesite una actualización.", "Try again. If it keeps happening, CrunchVita may need an update.", "Tente de novo. Se acontecer sempre, o CrunchVita pode precisar de uma atualização."},
    {"Crunchyroll no da permiso para este vídeo", "Crunchyroll won't allow this video", "A Crunchyroll não autoriza este vídeo"},
    {"Prueba con otro episodio. Si pasa con todos, revisa tu suscripción.", "Try another episode. If it happens with all of them, check your subscription.", "Tente outro episódio. Se acontecer com todos, verifique sua assinatura."},
    {"No queda memoria para el vídeo", "Not enough memory for the video", "Sem memória para o vídeo"},
    {"Cierra CrunchVita y ábrela otra vez.", "Close CrunchVita and open it again.", "Feche o CrunchVita e abra de novo."},
    {"Este episodio ya no está disponible", "This episode is no longer available", "Este episódio não está mais disponível"},
    {"Puede que Crunchyroll lo haya retirado.", "Crunchyroll may have removed it.", "A Crunchyroll pode tê-lo retirado."},
    {"Crunchyroll cortó el vídeo", "Crunchyroll cut off the video", "A Crunchyroll interrompeu o vídeo"},
    {"El episodio no se pudo reproducir", "The episode could not be played", "Não foi possível reproduzir o episódio"},
    {"Prueba otra vez o elige otro.", "Try again or pick another one.", "Tente de novo ou escolha outro."},
    {"Mi lista no ha cambiado: ", "Your list has not changed: ", "Sua lista não mudou: "},
    // Preparar la consola
    {"Permiso para plugins", "Plugin permission", "Permissão para plugins"},
    {"Plugin kubridge", "kubridge plugin", "Plugin kubridge"},
    {"Módulo de Widevine", "Widevine module", "Módulo do Widevine"},
    {"Preparar", "Set up", "Preparar"},
    {"la consola", "your console", "o console"},
    {"Solo se hace una vez.", "You only do this once.", "Só é preciso uma vez."},
    {"Sin esto se puede mirar el", "Without it you can browse", "Sem isto dá para ver o"},
    {"catálogo, pero no ver vídeos.", "but not watch videos.", "catálogo, mas não vídeos."},
    {"%d de 3", "%d of 3", "%d de 3"},
    {"Listo", "Ready", "Pronto"},
    {"Después", "Later", "Depois"},
    {"Comprobar", "Check", "Verificar"},
    {"Más tarde", "Later", "Mais tarde"},
    {"Abre los ajustes de HENkaku", "Open HENkaku Settings", "Abra os ajustes do HENkaku"},
    {"Activa «Enable Unsafe Homebrew»", "Turn on “Enable Unsafe Homebrew”", "Ative “Enable Unsafe Homebrew”"},
    {"Vuelve a abrir CrunchVita", "Open CrunchVita again", "Abra o CrunchVita de novo"},
    {"Si ya estaba activado, reinicia la consola.", "If it was already on, restart the console.", "Se já estava ativado, reinicie o console."},
    {"Baja kubridge.skprx de github.com/bythos14/kubridge", "Get kubridge.skprx from github.com/bythos14/kubridge", "Baixe kubridge.skprx de github.com/bythos14/kubridge"},
    {"Cópialo a ur0:tai/", "Copy it to ur0:tai/", "Copie para ur0:tai/"},
    {"Abre ur0:tai/config.txt y, debajo de *KERNEL, añade:", "Open ur0:tai/config.txt and, below *KERNEL, add:", "Abra ur0:tai/config.txt e, abaixo de *KERNEL, adicione:"},
    {"Reinicia la consola", "Restart the console", "Reinicie o console"},
    {"Es el mismo que usan muchos ports de Android.", "Many Android ports use the same one.", "É o mesmo que muitos ports de Android usam."},
    {"Comprobando y guardando...", "Checking and saving...", "Verificando e salvando..."},
    {"Descargando de Google...", "Downloading from Google...", "Baixando do Google..."},
    {",", ".", ","},  // la coma de los decimales
    {"%s de %s MB", "%s of %s MB", "%s de %s MB"},
    {"Quedan unos %d s", "About %d s left", "Faltam uns %d s"},
    {"Quedan unos %d min", "About %d min left", "Faltam uns %d min"},
    {"En el PC, con Python 3, ejecuta tools/cdm.py de CrunchVita", "On a PC with Python 3, run CrunchVita's tools/cdm.py", "No PC, com Python 3, execute tools/cdm.py do CrunchVita"},
    {"Copia libwidevinecdm.so, por FTP o USB, a esta carpeta:", "Copy libwidevinecdm.so over FTP or USB to this folder:", "Copie libwidevinecdm.so, por FTP ou USB, para esta pasta:"},
    {"Pulsa START para comprobarlo", "Press START to check it", "Pressione START para verificar"},
    {"Es la pieza de Google que permite ver vídeo protegido.", "It's the Google component that plays protected video.", "É a peça do Google que permite ver vídeo protegido."},
    {"CrunchVita no puede incluirla: se baja de los servidores", "CrunchVita can't include it: it is downloaded from", "O CrunchVita não pode incluí-la: ela é baixada dos"},
    {"de Google y se usa tal cual.", "Google's servers and used as is.", "servidores do Google e usada como está."},
    {"Descargar aquí", "Download here", "Baixar aqui"},
    {"Con un PC", "With a PC", "Com um PC"},
    {"8 MB, menos de un minuto", "8 MB, under a minute", "8 MB, menos de um minuto"},
    {"Con Python, y copiarlo", "Using Python, then copy", "Com Python, e copiar"},
    {"Aún falta: ", "Still missing: ", "Ainda falta: "},
    {"Módulo descargado y comprobado", "Module downloaded and verified", "Módulo baixado e verificado"},
    {"Cancelado", "Canceled", "Cancelado"},
    {"Google ya no ofrece esa imagen. Usa la opción del PC.", "Google no longer offers that image. See the CrunchVita page.", "O Google não oferece mais essa imagem. Veja a página do CrunchVita."},
    {"Se cortó la descarga. Prueba otra vez.", "The download was interrupted. Try again.", "O download foi interrompido. Tente de novo."},
    {"Lo descargado no es lo esperado", "The download is not what was expected", "O arquivo baixado não é o esperado"},
    {"No se pudo guardar. ¿Queda sitio en la tarjeta?", "Could not save it. Is the memory card full?", "Não foi possível salvar. Há espaço no cartão?"},
};
const struct { const char *codigo, *nombre; } kNombres[] = {
    {"ja-JP", N_("Japonés")}, {"es-419", N_("Español (Latinoamérica)")}, {"es-ES", N_("Español (España)")}, {"en-US", N_("Inglés")},
    {"pt-BR", N_("Portugués (Brasil)")}, {"pt-PT", N_("Portugués (Portugal)")}, {"fr-FR", N_("Francés")}, {"de-DE", N_("Alemán")},
    {"it-IT", N_("Italiano")}, {"ru-RU", N_("Ruso")}, {"ar-SA", N_("Árabe")}, {"ar-ME", N_("Árabe")}, {"hi-IN", N_("Hindi")}, {"ta-IN", N_("Tamil")},
    {"te-IN", N_("Telugu")}, {"ko-KR", N_("Coreano")}, {"zh-CN", N_("Chino")}, {"zh-TW", N_("Chino (Taiwán)")}, {"zh-HK", N_("Cantonés")},
    {"id-ID", N_("Indonesio")}, {"ms-MY", N_("Malayo")}, {"th-TH", N_("Tailandés")}, {"vi-VN", N_("Vietnamita")}, {"tl-PH", N_("Filipino")}, {"tr-TR", N_("Turco")},
    {"pl-PL", N_("Polaco")}, {"ca-ES", N_("Catalán")}, {"", N_("Sin subtítulos")}};
std::atomic<int> g_cual{0};  // 0 es, 1 en, 2 pt
}  // namespace

void ponIdioma(const std::string& i) { g_cual = i == "es" ? 0 : i == "pt" ? 2 : 1; }
const char* idioma() { return g_cual == 0 ? "es" : g_cual == 2 ? "pt" : "en"; }
const char* idiomaCatalogo() { return g_cual == 0 ? "es-419" : g_cual == 2 ? "pt-BR" : "en-US"; }

const char* T(const char* es) {
    static const auto tabla = [] {
        std::unordered_map<std::string_view, const Texto*> m;
        for (const Texto& t : kTextos) m.emplace(t.es, &t);
        return m;
    }();
    if (g_cual == 0) return es;
    const auto i = tabla.find(es);
    return i == tabla.end() ? es : g_cual == 2 ? i->second->pt : i->second->en;
}

const char* nombreIdioma(const std::string& c) {
    for (auto& n : kNombres) if (c == n.codigo) return T(n.nombre);
    return c.c_str();
}

int ordenIdioma(const std::string& c) {
    if (c.empty()) return -2;
    if (c.compare(0, 2, idioma()) == 0) return -1;
    int i = 0;
    for (auto& n : kNombres) { if (c == n.codigo) break; i++; }
    return i;
}

}  // namespace cv
