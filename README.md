# Şifreli Kapı Kilidi (AT89C51)

AT89C51 mikrodenetleyicisi ile yapılmış, keypad'den girilen 4 haneli şifreyle kapı açan bir güvenlik sistemi. Kod **Keil µVision (C51)** ile yazıldı, devre **Proteus 8** ile simüle edildi.

## Devre şeması

![Proteus devre şeması](CodedDoor/img/devre.png)

## Senaryo

1. Açılışta LCD'de **"Şifre giriniz:"** yazar. Girilen her rakam ekranda `*` olarak görünür.
2. **=** tuşu şifreyi onaylar, **ON/C** tuşu girişi siler.
3. **Şifre doğruysa:** yeşil LED yanar, motor kapıyı açar (2 sn), kapı 3 sn açık kalır, motor kapıyı kapatır.
4. **Şifre yanlışsa:** kırmızı LED yanar, buzzer kısa bir bip sesi verir, LCD'de kalan hak gösterilir.
5. **3 yanlış denemede** sistem **30 saniye kilitlenir.** Alarm 3 sn çalar, LCD'de geri sayım görünür. Bu sürede keypad çalışmaz.
6. Şifre girmeden önce **÷** tuşuna basılırsa **şifre değiştirme** başlar: mevcut şifre, yeni şifre ve tekrarı istenir.
7. Bütün olaylar seri port üzerinden bilgisayara gönderilir (Proteus'ta **Virtual Terminal**).

Varsayılan şifre: **1234**. Değiştirilen şifre RAM'de tutulduğu için reset sonrası tekrar 1234 olur.

```mermaid
flowchart TD
    A[Şifre giriniz] --> B{Şifre doğru mu?}
    B -- Evet --> C[Yeşil LED + kapı açılır]
    C --> D[3 sn bekle, kapı kapanır]
    D --> A
    B -- Hayır --> E{3. hata mı?}
    E -- Hayır --> F[Kırmızı LED + bip, kalan hak]
    F --> A
    E -- Evet --> G[30 sn kilit, alarm, geri sayım]
    G --> A
    A -- ÷ tuşu --> H[Şifre değiştirme]
    H --> A
```

## Kullanılan konular

| Konu | Projedeki karşılığı |
|---|---|
| Keypad tarama + debounce | Şifre girişi |
| LCD (HD44780) | Mesajlar ve geri sayım |
| Timer 0 kesmesi | 30 sn kilit geri sayımı (50 ms × 20 = 1 sn) |
| Seri haberleşme (UART) | Olay kaydı, 9600 baud |
| DC motor + L293D | Kapının açılıp kapanması |
| Port 0 (open-drain) | LED ve buzzer, aktif düşük sürülür |

## Malzemeler (Proteus)

| Malzeme | Proteus adı |
|---|---|
| Mikrodenetleyici | AT89C51 |
| 16x2 LCD | LM016L |
| 4x4 keypad | KEYPAD-SMALLCALC |
| Motor sürücü | L293D |
| DC motor | MOTOR-DC |
| Yeşil / kırmızı LED | LED-GREEN, LED-RED |
| 2 adet direnç (220 Ω) | RES |
| Buzzer | BUZZER |
| Seri terminal | VIRTUAL TERMINAL |

## Bağlantılar

| Birim | Pin | 8051 |
|---|---|---|
| Keypad | A, B, C, D (satırlar) | P1.0 – P1.3 |
| Keypad | 1, 2, 3, 4 (sütunlar) | P1.4 – P1.7 |
| LCD | D0 – D7 | P2.0 – P2.7 |
| LCD | RS, RW, E | P3.5, P3.6, P3.7 |
| LCD | VSS, VEE / VDD | GROUND / POWER |
| Virtual Terminal | RXD | P3.1 (TxD) |
| L293D | IN1 (pin 2), IN2 (pin 7) | P3.2, P3.3 |
| L293D | EN1 (pin 1), VSS (16), VS (8) | POWER |
| L293D | OUT1 (pin 3), OUT2 (pin 6) | Motorun iki ucu |
| Yeşil LED | POWER → 220 Ω → LED → | P0.0 |
| Kırmızı LED | POWER → 220 Ω → LED → | P0.1 |
| Buzzer | POWER → buzzer → | P0.2 |
| 8051 | EA (31) | POWER |

**Neden aktif düşük?** P0'ın içinde pull-up direnci yoktur (open-drain). P0 pini 0 yapıldığında akımı toprağa çekebilir ama 1 yapıldığında gerilim veremez. Bu yüzden LED ve buzzer'ın bir ucu +5V'a bağlanır, pin **0 olunca yanar/öter**.

## Çalıştırma

1. **Keil:** `src/sifreli_kapi.c` dosyasıyla AT89C51 projesi oluşturun.
   - **Options for Target → Target:** Xtal = **11.0592** MHz
   - **Output:** **Create HEX File** işaretli
   - **F7** ile derleyin.
2. **Proteus:**
   - AT89C51 → **Program File:** oluşan `.hex`, **Clock Frequency:** `11.0592MHz`
   - **Virtual Terminal** → Baud Rate **9600**, 8 veri biti, parity yok, 1 stop biti
   - **BUZZER** → Operating Voltage **5V**
3. ▶ ile simülasyonu başlatın.

## Notlar

- Kristal **11.0592 MHz** seçildi, çünkü bu frekans 9600 baud'u hatasız verir (TH1 = FDh).
- Timer 0 mod 1'de çalışır: 50 ms için TH0:TL0 = **4C00h** (65536 − 46080).
- Kesme ile ana program arasında paylaşılan değişkenler `volatile` olarak tanımlandı.
- Proteus'ta "Pin ... does not exist in child module" uyarısı alırsanız AT89C51'i silip yeniden ekleyin ya da **AT89C52** kullanın. Kod değişmeden çalışır.
- Devrede pil kullanmayın. Proteus'ta besleme için **POWER** ve **GROUND** terminalleri yeterlidir.
- **Buzzer sesi hakkında:** Simülasyonda buzzer doğru sürülüyor ama bazı bilgisayarlarda Proteus'un **BUZZER** parçası hoparlörden ses vermiyor. Buzzer'ın çalıştığı, P0.2 pininin (pin 37) beklenen anlarda **maviye (lojik 0)** dönmesinden anlaşılabilir:
  - her yanlış şifrede 0,3 sn (kısa bip),
  - 3. yanlış denemede 3 sn (alarm).

  Gerçek devrede aktif bir 5V buzzer bu anlarda öter. Buzzer'ın önüne seri direnç koymayın; gerilimi düşürüp çalışmasını engeller.
