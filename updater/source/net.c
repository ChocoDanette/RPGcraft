// RPGcraft (mise a jour) - Wi-Fi et telechargement HTTPS
//
// En mode DS, la console ne sait se connecter qu'aux reseaux ouverts ou WEP
// (pas WPA/WPA2). On essaie dans l'ordre :
//   1. le dernier reseau ouvert choisi ici, memorise sur la carte SD ;
//   2. les connexions enregistrees dans les parametres DS de la console ;
//   3. un reseau ouvert choisi dans la liste.

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <curl/curl.h>
#include <dswifi9.h>
#include <nds.h>
#include <zlib.h>

#include "net.h"
#include "racines_bin.h"

// Release a adresse fixe, mise a jour par .github/workflows/build.yml
#define RELEASE_URL "https://github.com/ChocoDanette/RPGcraft/releases/download/console/"

#define WIFI_CFG        "fat:/rpgcraft-maj.cfg"
#define CONNECT_FRAMES  (25 * 60)
#define SCAN_FRAMES     (15 * 60)
#define CONNECT_TRIES   3
#define LIST_ROWS       8

// Le chiffrement demande bien plus de pile que les 16 Ko de la pile principale
#define DOWNLOAD_STACK  (64 * 1024)

bool Net_Init(void)
{
    if (curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK)
        return false;
    // Sur 3DS avec une R4 on est en mode DS ; si l'appli est un jour lancee en
    // mode DSi, DSWifi pourra aussi utiliser les reseaux WPA2.
    return Wifi_InitDefault(INIT_ONLY | WIFI_ATTEMPT_DSI_MODE);
}

// Garde entre les telechargements : les connexions HTTPS deja ouvertes
// resservent, ce qui evite de refaire leur negociation, tres lente ici.
static CURL *curl;

void Net_Stop(void)
{
    curl_easy_cleanup(curl);
    curl = NULL;
    Wifi_DisconnectAP();
    Wifi_DisableWifi();
}

static void wait_frames(int frames)
{
    while (frames-- > 0)
        cothread_yield_irq(IRQ_VBLANK);
}

// Remet DSWifi au repos. Apres un echec, il doit y revenir avant de pouvoir
// chercher ou se connecter a nouveau. Ne pas utiliser Wifi_DisableWifi() ici :
// la file d'envoi reste bloquee et la recherche ne trouve plus rien.
static void reset_wifi(void)
{
    Wifi_DisconnectAP();
    wait_frames(30);
    Wifi_IdleMode();
    wait_frames(30);
}

typedef enum {
    CONNECT_OK,
    CONNECT_FAILED,
    CONNECT_CANCELLED, // B
} ConnectResult;

// Attend la fin de la connexion en cours, en affichant chaque etape.
static ConnectResult wait_connection(void)
{
    static const char *steps[] = {
        [ASSOCSTATUS_SEARCHING]      = "recherche",
        [ASSOCSTATUS_AUTHENTICATING] = "authentification",
        [ASSOCSTATUS_ASSOCIATING]    = "association",
        [ASSOCSTATUS_ACQUIRINGDHCP]  = "adresse IP",
    };
    int last = -1;
    const char *step = "demarrage";
    ConnectResult result = CONNECT_FAILED;

    for (int i = 0; i < CONNECT_FRAMES; i++)
    {
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        int status = Wifi_AssocStatus();
        if (status == ASSOCSTATUS_ASSOCIATED)
        {
            printf("Connecte !\n");
            return CONNECT_OK;
        }
        if (keysDown() & KEY_B)
        {
            result = CONNECT_CANCELLED;
            break;
        }
        if (status == ASSOCSTATUS_CANNOTCONNECT)
            break;
        if (status != last && status >= ASSOCSTATUS_SEARCHING
            && status <= ASSOCSTATUS_ACQUIRINGDHCP)
        {
            step = steps[status];
            printf(" - %s\n", step);
            last = status;
        }
    }
    if (result == CONNECT_FAILED)
        printf("Echec a l'etape : %s\n", step);
    reset_wifi();
    return result;
}

// Cherche un reseau ouvert par son nom. Le partage d'un telephone change
// d'adresse et de canal a chaque activation : on ne retient que le nom.
static ConnectResult find_open(const char *ssid, Wifi_AccessPoint *ap)
{
    Wifi_ScanMode();
    for (int i = 0; i < SCAN_FRAMES; i++)
    {
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        if (keysDown() & KEY_B)
            return CONNECT_CANCELLED;
        for (int k = 0; k < Wifi_GetNumAP(); k++)
        {
            if (Wifi_GetAPData(k, ap) == WIFI_RETURN_OK
                && ap->security_type == AP_SECURITY_OPEN
                && strcmp(ap->ssid, ssid) == 0)
                return CONNECT_OK;
        }
    }
    printf("Reseau introuvable.\n");
    return CONNECT_FAILED;
}

static ConnectResult connect_open(const char *ssid)
{
    printf("Reseau \"%s\"\n(B : choisir un autre reseau)\n", ssid);

    for (int i = 1; i <= CONNECT_TRIES; i++)
    {
        Wifi_AccessPoint ap;
        ConnectResult result = find_open(ssid, &ap);
        if (result != CONNECT_OK)
        {
            reset_wifi();
            return result;
        }

        printf("Essai %d/%d (canal %d, signal %d)\n", i, CONNECT_TRIES,
               ap.channel, ap.rssi);
        Wifi_SetIP(0, 0, 0, 0, 0); // adresse automatique (DHCP)
        if (Wifi_ConnectOpenAP(&ap) != 0)
            return CONNECT_FAILED;
        result = wait_connection();
        if (result != CONNECT_FAILED)
            return result;
    }
    return CONNECT_FAILED;
}

static bool load_ssid(char ssid[33])
{
    FILE *f = fopen(WIFI_CFG, "rb");
    if (f == NULL)
        return false;
    size_t n = fread(ssid, 1, 32, f);
    fclose(f);
    ssid[n] = '\0';
    return ssid[0] != '\0';
}

static void save_ssid(const char *ssid)
{
    FILE *f = fopen(WIFI_CFG, "wb");
    if (f == NULL)
        return;
    fwrite(ssid, 1, strlen(ssid), f);
    fclose(f);
}

// Liste des reseaux ouverts captes. Renvoie false si l'utilisateur annule.
static bool choose_open(char ssid[33])
{
    int cursor = 0;

    Wifi_ScanMode();
    for (int frame = 0; ; frame++)
    {
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        int keys = keysDown();
        if (keys & KEY_B)
        {
            consoleClear();
            Wifi_IdleMode();
            return false;
        }

        // On ne redessine que 4 fois par seconde, sauf si on appuie
        if (frame % 15 != 0 && keys == 0)
            continue;

        static char names[LIST_ROWS][33];
        int count = 0, locked = 0;
        for (int i = 0; i < Wifi_GetNumAP(); i++)
        {
            Wifi_AccessPoint ap;
            if (Wifi_GetAPData(i, &ap) != WIFI_RETURN_OK || ap.ssid_len == 0)
                continue;
            if (ap.security_type != AP_SECURITY_OPEN)
                locked++;
            else if (count < LIST_ROWS)
                strcpy(names[count++], ap.ssid);
        }

        if ((keys & KEY_DOWN) && cursor < count - 1)
            cursor++;
        if ((keys & KEY_UP) && cursor > 0)
            cursor--;
        if (cursor >= count)
            cursor = count > 0 ? count - 1 : 0;

        if ((keys & KEY_A) && count > 0)
        {
            strcpy(ssid, names[cursor]);
            consoleClear();
            return true;
        }

        consoleClear();
        printf("Reseaux Wi-Fi sans mot de passe\n\n");
        for (int i = 0; i < count; i++)
            printf("%c %.28s\n", i == cursor ? '>' : ' ', names[i]);
        if (count == 0)
            printf("  recherche...\n");
        printf("\n%d reseau(x) avec mot de passe :\n"
               "la DS ne gere pas le WPA/WPA2.\n\n"
               "A : se connecter\nB : annuler\n", locked);
    }
}

bool Net_Connect(void)
{
    char ssid[33];

    if (Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED)
        return true;

    if (load_ssid(ssid) && connect_open(ssid) == CONNECT_OK)
        return true;

    if (Wifi_GetData(WIFIGETDATA_NUMWFCAPS, 0, NULL) > 0)
    {
        printf("Connexion DS enregistree\n(B : choisir un autre reseau)\n");
        Wifi_AutoConnect();
        if (wait_connection() == CONNECT_OK)
            return true;
    }

    if (!choose_open(ssid))
        return false;
    save_ssid(ssid);
    return connect_open(ssid) == CONNECT_OK;
}

// Telechargement
// --------------

typedef struct {
    const char *name;
    const char *path;
    FILE *file;
    uint32_t crc;
    char *err;
    size_t err_size;
    bool ok;
} Job;

static size_t on_data(char *data, size_t size, size_t count, void *arg)
{
    Job *job = arg;
    job->crc = crc32(job->crc, (const Bytef *)data, size * count);
    return fwrite(data, size, count, job->file);
}

static int on_progress(void *arg, curl_off_t total, curl_off_t now,
                       curl_off_t up_total, curl_off_t up_now)
{
    // "now" reste a 0 pendant la redirection vers le serveur de fichiers
    if (now > 0 && total > 0)
        printf("\r%d / %d Ko ", (int)(now / 1024), (int)(total / 1024));
    return 0;
}

static void explain(Job *job, CURLcode res, long http)
{
    if (res == CURLE_PEER_FAILED_VERIFICATION)
    {
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        snprintf(job->err, job->err_size,
                 "certificat de GitHub refuse.\nVerifie la date de la console :\n%02d/%02d/%04d",
                 t->tm_mday, t->tm_mon + 1, t->tm_year + 1900);
    }
    else if (res == CURLE_HTTP_RETURNED_ERROR && http == 404)
        snprintf(job->err, job->err_size,
                 "aucun build publie. Lance\nd'abord l'action sur GitHub.");
    else if (res == CURLE_HTTP_RETURNED_ERROR)
        snprintf(job->err, job->err_size, "erreur %ld de GitHub", http);
    else if (res == CURLE_WRITE_ERROR)
        snprintf(job->err, job->err_size, "ecriture impossible,\ncarte SD pleine ?");
    else
        snprintf(job->err, job->err_size, "%s (%d)", curl_easy_strerror(res), res);
}

static int download_thread(void *arg)
{
    Job *job = arg;

    job->crc = crc32(0, NULL, 0);
    job->file = fopen(job->path, "wb");
    if (job->file == NULL)
    {
        snprintf(job->err, job->err_size, "ecriture impossible sur la SD");
        return 0;
    }

    if (curl == NULL)
        curl = curl_easy_init();
    if (curl == NULL)
    {
        fclose(job->file);
        snprintf(job->err, job->err_size, "memoire insuffisante");
        return 0;
    }

    struct curl_blob roots = {
        .data = (void *)racines_bin,
        .len = racines_bin_size,
        .flags = CURL_BLOB_COPY,
    };
    curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &roots);

    char url[160];
    snprintf(url, sizeof(url), RELEASE_URL "%s", job->name);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "RPGcraft-maj");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    // La negociation HTTPS est lente sur le processeur de la DS
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 120L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, job);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);

    CURLcode res = curl_easy_perform(curl);
    long http = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);

    if (fclose(job->file) != 0 && res == CURLE_OK)
        res = CURLE_WRITE_ERROR;

    if (res == CURLE_OK)
        job->ok = true;
    else
        explain(job, res, http);
    return 0;
}

bool Net_Download(const char *file, const char *path, uint32_t *crc,
                  char *err, size_t err_size)
{
    Job job = { .name = file, .path = path, .err = err, .err_size = err_size };

    cothread_t t = cothread_create(download_thread, &job, DOWNLOAD_STACK, 0);
    if (t < 0)
    {
        snprintf(err, err_size, "memoire insuffisante");
        return false;
    }
    while (!cothread_has_joined(t))
        cothread_yield_irq(IRQ_VBLANK);
    cothread_delete(t);
    *crc = job.crc;
    return job.ok;
}
