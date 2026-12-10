/*
 *  SIFRELI KAPI KILIDI  -  AT89C51
 *
 * Senaryo:
 *   - Kullanici keypad ile 4 haneli sifre girer (ekranda * gorunur).
 *   - '=' ile onaylar, ON/C ile girisi siler.
 *   - Sifre dogruysa: yesil LED yanar, motor kapiyi acar,
 *     3 sn bekler, kapiyi kapatir.
 *   - Sifre yanlissa: kirmizi LED + kisa bip, kalan hak gosterilir.
 *   - 3 yanlis denemede sistem 30 sn kilitlenir (Timer 0 kesmesi
 *     ile geri sayim), alarm 3 sn calar.
 *   - '/' (bolu) tusu ile sifre degistirilebilir.
 *   - Tum olaylar seri port ile bilgisayara (Virtual Terminal)
 *     kaydedilir.
 *
 * Baglantilar:
 *   Keypad satir A-D   -> P1.0-P1.3
 *   Keypad sutun 1-4   -> P1.4-P1.7
 *   LCD D0-D7          -> P2.0-P2.7
 *   LCD RS, RW, E      -> P3.5, P3.6, P3.7
 *   Seri port TxD      -> P3.1  (Virtual Terminal RXD)
 *   L293D IN1, IN2     -> P3.2, P3.3
 *   Yesil LED          -> P0.0  (aktif dusuk)
 *   Kirmizi LED        -> P0.1  (aktif dusuk)
 *   Buzzer             -> P0.2  (aktif dusuk)
 *
 * Kristal: 11.0592 MHz (9600 baud icin)
 * ============================================================
 */

#include <reg51.h>

/* ---------------- Ayarlar ---------------- */
#define LCD_PORT       P2
#define KEYPAD         P1
#define SIFRE_UZUNLUK  4
#define MAKS_HATA      3
#define KILIT_SURESI   30      /* saniye */
#define ALARM_SURESI   3       /* saniye */

/* P0 cikislari aktif dusuk: 0 = yanar, 1 = soner */
#define ACIK    0
#define KAPALI  1

/* ---------------- Pinler ---------------- */
sbit RS = P3^5;
sbit RW = P3^6;
sbit EN = P3^7;

sbit MOTOR_IN1 = P3^2;
sbit MOTOR_IN2 = P3^3;

sbit LED_YESIL   = P0^0;
sbit LED_KIRMIZI = P0^1;
sbit BUZZER      = P0^2;

/* ---------------- Tablolar ---------------- */
unsigned char code tuslar[4][4] = {
    {'7', '8', '9', '/'},
    {'4', '5', '6', '*'},
    {'1', '2', '3', '-'},
    {'C', '0', '=', '+'}
};

unsigned char code satir_maske[4] = {0xFE, 0xFD, 0xFB, 0xF7};

/* ---------------- Degiskenler ---------------- */
unsigned char sifre[SIFRE_UZUNLUK] = {'1', '2', '3', '4'};
unsigned char girilen[SIFRE_UZUNLUK];
unsigned char hata_sayisi = 0;

/* Kesme ile ana program arasinda paylasilanlar: volatile */
volatile unsigned char tik = 0;            /* 50 ms sayaci        */
volatile unsigned char kalan_sure = 0;     /* kilit geri sayimi   */
volatile unsigned char saniye_bayrak = 0;  /* 1 sn gecti bilgisi  */

/* ============================================================
 *  GECIKME
 * ============================================================ */
void bekle_ms(unsigned int ms)            /* yaklasik 1 ms */
{
    unsigned int i, j;
    for (i = 0; i < ms; i++)
        for (j = 0; j < 115; j++);
}

/* ============================================================
 *  TIMER 0 KESMESI  (her 50 ms)
 *  11.0592 MHz -> 1 makine cevrimi = 1.085 us
 *  50 ms = 46080 sayim -> 65536 - 46080 = 19456 = 4C00h
 * ============================================================ */
void timer0_ISR(void) interrupt 1
{
    TH0 = 0x4C;
    TL0 = 0x00;

    tik++;
    if (tik >= 20)                  /* 20 x 50 ms = 1 sn */
    {
        tik = 0;
        if (kalan_sure > 0)
        {
            kalan_sure--;
            saniye_bayrak = 1;
        }
    }
}

/* ============================================================
 *  SERI PORT  (9600 baud, mod 1)
 * ============================================================ */
void seri_veri(unsigned char c)
{
    SBUF = c;
    while (TI == 0);
    TI = 0;
}

void seri_yazi(char *s)
{
    while (*s)
        seri_veri(*s++);
}

/* ============================================================
 *  LCD
 * ============================================================ */
void lcd_komut(unsigned char komut)
{
    RS = 0;
    RW = 0;
    LCD_PORT = komut;
    EN = 1;
    bekle_ms(1);
    EN = 0;
    bekle_ms(2);
}

void lcd_veri(unsigned char veri)
{
    RS = 1;
    RW = 0;
    LCD_PORT = veri;
    EN = 1;
    bekle_ms(1);
    EN = 0;
    bekle_ms(2);
}

void lcd_yazi(char *s)
{
    while (*s)
        lcd_veri(*s++);
}

void lcd_git(unsigned char satir, unsigned char sutun)
{
    if (satir == 1)
        lcd_komut(0x80 + sutun);
    else
        lcd_komut(0xC0 + sutun);
}

void lcd_temizle(void)
{
    lcd_komut(0x01);
    bekle_ms(2);
    lcd_komut(0x80);
}

/* Bir satiri yazar, kalan yeri boslukla doldurur */
void lcd_satir(unsigned char satir, char *s)
{
    unsigned char n = 0;
    lcd_git(satir, 0);
    while (*s)
    {
        lcd_veri(*s++);
        n++;
    }
    while (n < 16)
    {
        lcd_veri(' ');
        n++;
    }
}

void lcd_baslat(void)
{
    bekle_ms(20);
    lcd_komut(0x38);        /* 8 bit, 2 satir, 5x7      */
    lcd_komut(0x0C);        /* ekran acik, imlec kapali */
    lcd_komut(0x06);        /* imlec saga kaysin        */
    lcd_temizle();
}

/* ============================================================
 *  KEYPAD
 * ============================================================ */
unsigned char tus_oku(void)
{
    unsigned char satir, sutun;

    while (1)
    {
        for (satir = 0; satir < 4; satir++)
        {
            KEYPAD = satir_maske[satir];
            sutun = KEYPAD & 0xF0;

            if (sutun != 0xF0)
            {
                bekle_ms(20);                       /* debounce */
                sutun = KEYPAD & 0xF0;
                if (sutun == 0xF0)
                    continue;

                while ((KEYPAD & 0xF0) != 0xF0);    /* birakilmasini bekle */

                if (sutun == 0xE0) return tuslar[satir][0];
                if (sutun == 0xD0) return tuslar[satir][1];
                if (sutun == 0xB0) return tuslar[satir][2];
                if (sutun == 0x70) return tuslar[satir][3];
            }
        }
    }
}

/* ============================================================
 *  MOTOR (L293D)
 * ============================================================ */
void motor_ileri(void) { MOTOR_IN1 = 1; MOTOR_IN2 = 0; }
void motor_geri(void)  { MOTOR_IN1 = 0; MOTOR_IN2 = 1; }
void motor_dur(void)   { MOTOR_IN1 = 0; MOTOR_IN2 = 0; }

/* ============================================================
 *  SIFRE ISLEMLERI
 * ============================================================ */

/*
 * Keypad'den 4 haneli sifre okur, ekranda * gosterir.
 * Donus: '=' -> sifre onaylandi
 *        '/' -> sifre degistirme istendi (degistir_izni = 1 ise)
 */
unsigned char sifre_al(unsigned char *hedef, char *baslik,
                       unsigned char degistir_izni)
{
    unsigned char adet = 0;
    unsigned char tus;

    lcd_satir(1, baslik);
    lcd_satir(2, "");
    lcd_git(2, 0);

    while (1)
    {
        tus = tus_oku();

        if (tus >= '0' && tus <= '9')
        {
            if (adet < SIFRE_UZUNLUK)
            {
                hedef[adet] = tus;
                adet++;
                lcd_veri('*');              /* sifre gizli kalsin */
            }
        }
        else if (tus == 'C')                /* girisi sil */
        {
            adet = 0;
            lcd_satir(2, "");
            lcd_git(2, 0);
        }
        else if (tus == '=')
        {
            if (adet == SIFRE_UZUNLUK)
                return '=';
        }
        else if (tus == '/' && degistir_izni && adet == 0)
        {
            return '/';
        }
    }
}

unsigned char sifre_esit(unsigned char *a, unsigned char *b)
{
    unsigned char i;
    for (i = 0; i < SIFRE_UZUNLUK; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

/* ============================================================
 *  SENARYO ADIMLARI
 * ============================================================ */
void kapi_ac(void)
{
    LED_YESIL = ACIK;
    seri_yazi("[OK] Giris basarili. Kapi aciliyor.\r\n");

    lcd_satir(1, "Erisim onaylandi");
    lcd_satir(2, "Kapi aciliyor..");
    motor_ileri();
    bekle_ms(2000);
    motor_dur();

    lcd_satir(2, "Kapi acik");
    bekle_ms(3000);

    lcd_satir(2, "Kapi kapaniyor..");
    motor_geri();
    bekle_ms(2000);
    motor_dur();

    LED_YESIL = KAPALI;
    seri_yazi("[OK] Kapi kapandi.\r\n");
}

void hatali_giris(void)
{
    LED_KIRMIZI = ACIK;
    BUZZER = ACIK;

    seri_yazi("[!] Hatali sifre. Deneme: ");
    seri_veri(hata_sayisi + '0');
    seri_veri('/');
    seri_veri(MAKS_HATA + '0');
    seri_yazi("\r\n");

    lcd_satir(1, "Hatali sifre!");
    lcd_satir(2, "Kalan hak: ");
    lcd_git(2, 11);
    lcd_veri((MAKS_HATA - hata_sayisi) + '0');

    bekle_ms(300);
    BUZZER = KAPALI;                /* kisa bip */
    bekle_ms(1700);
    LED_KIRMIZI = KAPALI;
}

void kilitle(void)
{
    seri_yazi("[ALARM] 3 hatali deneme! Sistem 30 sn kilitlendi.\r\n");

    LED_KIRMIZI = ACIK;
    BUZZER = ACIK;
    lcd_satir(1, "SISTEM KILITLI!");

    tik = 0;
    saniye_bayrak = 1;              /* ilk degeri hemen goster */
    kalan_sure = KILIT_SURESI;      /* geri sayimi kesme yapar */

    while (kalan_sure > 0 || saniye_bayrak)
    {
        if (saniye_bayrak)
        {
            saniye_bayrak = 0;

            lcd_satir(2, "Bekleyin:    sn");
            lcd_git(2, 10);
            lcd_veri(kalan_sure / 10 + '0');
            lcd_veri(kalan_sure % 10 + '0');

            if (kalan_sure <= KILIT_SURESI - ALARM_SURESI)
                BUZZER = KAPALI;    /* alarm 3 sn calar */
        }
    }

    BUZZER = KAPALI;
    LED_KIRMIZI = KAPALI;
    hata_sayisi = 0;
    seri_yazi("[OK] Kilit kalkti.\r\n");
}

/* Yanlis girislerde ortak islem */
void yanlis_sifre(void)
{
    hata_sayisi++;
    if (hata_sayisi >= MAKS_HATA)
        kilitle();
    else
        hatali_giris();
}

void sifre_degistir(void)
{
    unsigned char yeni[SIFRE_UZUNLUK];
    unsigned char tekrar[SIFRE_UZUNLUK];
    unsigned char i;

    seri_yazi("[i] Sifre degistirme istendi.\r\n");

    sifre_al(girilen, "Mevcut sifre:", 0);
    if (!sifre_esit(girilen, sifre))
    {
        yanlis_sifre();
        return;
    }

    sifre_al(yeni,   "Yeni sifre:", 0);
    sifre_al(tekrar, "Tekrar giriniz:", 0);

    if (sifre_esit(yeni, tekrar))
    {
        for (i = 0; i < SIFRE_UZUNLUK; i++)
            sifre[i] = yeni[i];
        hata_sayisi = 0;
        lcd_satir(1, "Sifre degisti");
        lcd_satir(2, "");
        seri_yazi("[OK] Sifre degistirildi.\r\n");
    }
    else
    {
        lcd_satir(1, "Sifreler");
        lcd_satir(2, "eslesmedi!");
        seri_yazi("[!] Yeni sifreler eslesmedi.\r\n");
    }
    bekle_ms(2000);
}

/* ============================================================
 *  BASLANGIC AYARLARI
 * ============================================================ */
void sistem_baslat(void)
{
    motor_dur();
    LED_YESIL   = KAPALI;
    LED_KIRMIZI = KAPALI;
    BUZZER      = KAPALI;

    TMOD = 0x21;        /* Timer 1: mod 2 (baud), Timer 0: mod 1 (16 bit) */

    TH1  = 0xFD;        /* 9600 baud (11.0592 MHz) */
    SCON = 0x40;        /* seri port mod 1, sadece gonderme */
    TR1  = 1;

    TH0  = 0x4C;        /* 50 ms */
    TL0  = 0x00;
    ET0  = 1;           /* Timer 0 kesme izni */
    EA   = 1;           /* genel kesme izni   */
    TR0  = 1;

    lcd_baslat();
}

/* ============================================================
 *  ANA PROGRAM
 * ============================================================ */
void main(void)
{
    sistem_baslat();

    seri_yazi("\r\n=== Sifreli Kapi Sistemi ===\r\n");
    lcd_satir(1, "Sifreli Kapi");
    lcd_satir(2, "Sistemi v1.0");
    bekle_ms(1500);

    while (1)
    {
        if (sifre_al(girilen, "Sifre giriniz:", 1) == '/')
        {
            sifre_degistir();
            continue;
        }

        if (sifre_esit(girilen, sifre))
        {
            hata_sayisi = 0;
            kapi_ac();
        }
        else
        {
            yanlis_sifre();
        }
    }
}