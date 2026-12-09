HMS NEMO – Instruktion för trådlös manuell styrning

1. Systemöversikt
Systemet består av två ESP32-S3 och två Setebos-I Wireless FeatherWing.

Land ESP32: Ansluts till datorn via USB, tar emot kommandon från Python-programmet och skickar dem trådlöst.
Boat ESP32: Tar emot trådlösa kommandon, beräknar motorvärden och genererar PWM-signaler till ESC:erna.
Keyboard control: Python-program som läser tangentbordet och skickar rörelsekommandon till Land ESP32.

Kommunikationskedjan:
Keyboard (Python)
       ↓ USB
Land ESP32
       ↓ UART
Setebos-I
       ↓ Wireless 2.4 GHz
Setebos-I
       ↓ UART
Boat ESP32
       ↓ PWM
ESCs / Motors


2. Hämta koden från GitHub
Koden finns i branchen `Linnea` i HMS_NEMO-repositoryt, under mappen `manual_control`.

Repository:
https://github.com/NadjaSafstromer/HMS_NEMO

Om du inte redan har repositoryt lokalt:
git clone -b Linnea https://github.com/NadjaSafstromer/HMS_NEMO.git
cd HMS_NEMO

Om du redan har repositoryt och arbetar på en egen branch kan du klona `Linnea` till en separat mapp för att undvika konflikter med dina lokala ändringar:
git clone -b Linnea https://github.com/NadjaSafstromer/HMS_NEMO.git HMS_NEMO_manual_test


3. Kodstruktur
All kod som behövs för den manuella styrningen finns i `manual_control`.

manual_control/
│
├── boat_esp32/
│   ├── include/
│   │   ├── motor_command.h
│   │   ├── motor_mix.h
│   │   └── motor_pwm.h
│   ├── src/
│   │   ├── main.cpp
│   │   ├── motor_command.cpp
│   │   ├── motor_mix.cpp
│   │   └── motor_pwm.cpp
│   └── platformio.ini
│
├── land_esp32/
│   ├── src/
│   │   └── main.cpp
│   └── platformio.ini
│
└── src/
    └── keyboard_control.py

Land ESP32
| Fil 		 	| Funktion 
| `src/main.cpp` 	| Tar emot tangentbordskommandon via USB och skickar dem trådlöst via Setebos-I. 
| `platformio.ini` 	| Konfiguration för kompilering och uppladdning. 

Boat ESP32
| Fil | Funktion 
| `src/main.cpp` 	| Tar emot radiopaket och hanterar acceleration, retardation, riktningsbyte och failsafe.
| `motor_command.cpp` 	| Översätter tangentbordskommandon till rörelsekommandon. 
| `motor_mix.cpp` 	| Beräknar individuella motorvärden för de fyra motorerna.
| `motor_pwm.cpp` 	| Initierar PWM-utgångarna och genererar signaler till ESC:erna.
| `include/*.h` 	| Deklarationer för motormodulerna. 
| `platformio.ini` 	| Konfiguration för kompilering och uppladdning. 

Python
`manual_control/src/keyboard_control.py`

Läser tangentbordet, visar aktuell rörelseriktning och skickar kommandon kontinuerligt till Land ESP32.


4. Koppla ESP32 till Setebos-I
Samma koppling används på både Land och Boat.

| ESP32-S3 	| Setebos-I FeatherWing
| 3V3 		| 3V3 
| GND (G) 	| GND 
| GPIO17 	| U1RX 
| GPIO18 	| U1TX 
| 3V3 		| A0 

GPIO17 används som UART TX och GPIO18 som UART RX.

Konfiguration av Setebos-I
Solder bridge SJ4 ska vara lödd på båda FeatherWing-korten.
A0 (RPS) ska vara ansluten till 3,3 V vid uppstart.
Detta väljer Thyone-I, som använder proprietär 2,4 GHz-kommunikation istället för Bluetooth.
UART baud rate: 115200.
Båda radiomodulerna måste använda samma radioläge.

Använd 3,3 V, inte 5 V. Gör kopplingarna med strömmen frånkopplad.


5. Programvara som behövs
Visual Studio Code
PlatformIO IDE (extension i VS Code)
Python
Git

Installera Python-biblioteken:
python -m pip install pygame pyserial

PlatformIO hanterar installationen av ESP32-plattformen och Arduino-frameworket när projektet byggs.


6. Identifiera COM-portarna
Anslut ESP32-enheterna till datorn via USB.
Öppna Windows Device Manager (Enhetshanteraren) och titta under `Ports (COM & LPT)`.

Alternativt kan du köra:
pio device list

Anslut gärna en ESP32 i taget för att identifiera vilken COM-port som tillhör vilken enhet.

I min konfiguration används:

| Enhet 	| COM-port 
| Land ESP32 	| COM4 
| Boat ESP32 	| COM5

Dina COM-portar kan vara annorlunda.
Om de är annorlunda behöver du ändra `upload_port` och `monitor_port` i respektive `platformio.ini`.
Ändra även `SERIAL_PORT` i `keyboard_control.py` så att den motsvarar Land ESP32.

Exempel:
SERIAL_PORT = "COM4"


7. Ladda upp kod till Land ESP32
Öppna en terminal i VS Code från huvudmappen `HMS_NEMO`.
Gå till Land-projektet:
cd manual_control/land_esp32

Kompilera:
pio run

Ladda upp:
pio run -t upload --upload-port COM4

Byt ut COM4 mot din faktiska COM-port.
Öppna Serial Monitor för att kontrollera att programmet körs:
pio device monitor --port COM4 --baud 115200

Stäng Serial Monitor med `Ctrl + C` innan du startar Python-programmet.


8. Ladda upp kod till Boat ESP32
Öppna en separat terminal från huvudmappen `HMS_NEMO`.
cd manual_control/boat_esp32

Kompilera:
pio run

Ladda upp:
pio run -t upload --upload-port COM5

Öppna Serial Monitor:
pio device monitor --port COM5 --baud 115200

Byt ut COM5 mot din faktiska COM-port.
Vänta tills Boat ESP32 är redo. Uppstarten kan ta några sekunder på grund av ESC-initieringen.
Om du missar uppstartsmeddelandena kan du trycka på RESET på ESP32.

Om kommandot `pio` inte fungerar
PlatformIO kan vara installerat utan att finnas i Windows PATH.
Använd då PlatformIO-terminalen i VS Code eller kör programmet via dess fullständiga sökväg.

Kompilering:
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run

Uppladdning:
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -t upload --upload-port COM5

Serial Monitor:
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor --port COM5 --baud 115200

Samma kommandon fungerar för Land, men terminalen måste då stå i `land_esp32` och rätt COM-port måste användas.


9. Starta tangentbordsstyrningen
När båda ESP32-enheterna har rätt firmware uppladdad behöver de inte programmeras igen vid varje test. De startar automatiskt när de får ström.

1. Anslut Land ESP32 till datorn.
2. Starta Boat ESP32.
3. Öppna gärna Boat Serial Monitor för att kunna se mottagna kommandon och motorvärden.
4. Kontrollera att Land Serial Monitor är stängd.
5. Öppna en ny terminal i huvudmappen `HMS_NEMO`.
6. Kör:

python manual_control/src/keyboard_control.py

Om terminalen istället står i `manual_control`, kör:
python src/keyboard_control.py

Ett Pygame-fönster öppnas. Fönstret måste vara aktivt för att tangentbordsstyrningen ska fungera.

Tangentbordskommandon
| Tangent 			| Funktion 
| W / Pil upp 			| Framåt 
| S / Pil ned 			| Bakåt 
| A / Pil vänster 		| Rotera vänster 
| D / Pil höger 		| Rotera höger 
| Släpp rörelsetangenten 	| Gradvis stopp 
| X 				| Omedelbart stopp 

Håll ned tangenten för att fortsätta rörelsen och öka motorvärdena.


10. Funktioner i motorstyrningen
Den manuella styrningen innehåller funktioner för:

Gradvis acceleration när en rörelsetangent hålls ned.
Gradvis retardation när tangenten släpps.
Omedelbart stopp med X.
Riktningsbyte med retardation till neutralläge innan den nya riktningen aktiveras.
Kommunikations-failsafe om Boat inte längre tar emot kommandon.
Stopp om Pygame-fönstret förlorar fokus.
Blockering av rörelse tills rörelsetangenterna har släppts efter ett omedelbart stopp eller fokusförlust.


11. PWM-utgångar på Boat ESP32
Följande är GPIO-konfigurationen som användes vid PWM-integrationen. Kontrollera att den fortfarande överensstämmer med `motor_pwm.cpp` i den aktuella versionen.

| Motor 	| GPIO 
| Rear Left 	| GPIO4
| Rear Right 	| GPIO5
| Bow Left 	| GPIO11
| Bow Right 	| GPIO13

PWM-konfiguration:
| Parameter 		| Värde 
| Frekvens 		| 50 Hz 
| Period 		| 20 ms 
| Upplösning 		| 14 bit
| Neutral pulsbredd 	| 1500 µs
| Rear motors 		| 1200–1800 µs 
| Bow motors 		| 1400–1600 µs 
| Signalnivå 		| 3,3 V 

PWM-signalerna ansluts till respektive ESC:s signalingång. ESP32 och ESC:erna behöver en gemensam signaljord.

Motorerna ska inte anslutas direkt till ESP32. ESC:erna och motorerna behöver separat, korrekt dimensionerad strömförsörjning.

Kontrollera även att ESC:erna är kompatibla med PWM-frekvensen, signalnivån och pulsbreddsintervallet innan de ansluts.


12. Testa med oscilloskop
Testa först PWM-signalerna utan anslutna ESC:er och motorer.
Om NI myDAQ och NI ELVISmx används:

| NI myDAQ 	| Boat ESP32 
| AI 0+ 	| GPIO som ska mätas 
| AI 0− 	| GND 
| AGND 		| GND 

Inställningar i NI ELVISmx Oscilloscope
| Inställning 	| Värde 
| Channel 0 	| Enabled
| Source 	| AI 0 
| Channel 1 	| Disabled
| Coupling 	| DC 
| Probe 	| 1X 
| Volts/Div 	| 1 V
| Time/Div 	| 5 ms
| Trigger Type 	| Immediate

Förväntad signal i neutralläge
 Spänning: cirka 0–3,3 V.
 Period: 20 ms.
 Frekvens: 50 Hz.
 Pulsbredd: cirka 1,5 ms.
 Duty cycle: cirka 7,5 %.

Ändra Time/Div till 1 ms för att mäta pulsbredden mer exakt.
Använd Cursors för att mäta perioden och pulsbredden manuellt om den automatiska frekvensmätningen visar fel.

Tidigare mätresultat
GPIO4 har tidigare visat korrekt spänningsnivå och period. GPIO5, GPIO11 och GPIO13 gav däremot för låg uppmätt amplitud vid det tidigare testet.
Orsaken är ännu inte fastställd. Kontrollera därför samtliga fyra utgångar innan ESC:erna ansluts.

13. Rekommenderad testordning
Test A – Trådlös kommunikation
Test B – PWM utan motorer
Test C – Fysiska motorer

X är ett stoppkommando i mjukvaran och ersätter inte en fysisk nödstoppfunktion.


14. Vanliga problem
| Problem | Kontrollera 
| `pio` känns inte igen 			| Använd PlatformIO-terminalen eller den fullständiga sökvägen. 
| COM-port hittas inte 				| Kontrollera Device Manager och USB-kabeln. 
| Uppladdning misslyckas 			| Stäng Serial Monitor och Python-program som använder samma COM-port. 
| Python kan inte öppna COM-porten 		| Kontrollera `SERIAL_PORT` och stäng Land Serial Monitor. 
| Inga trådlösa kommandon tas emot 		| Kontrollera SJ4, A0, UART-koppling och strömförsörjning på båda Setebos-I. 
| Tangentbordet reagerar inte 			| Kontrollera att Pygame-fönstret är aktivt. 
| Boat visar `FAILSAFE` 			| Boat tar inte längre emot giltiga kommandon. Kontrollera Land, Python och radiokommunikationen. 
| Inga uppstartsmeddelanden visas 		| Serial Monitor kan ha öppnats efter att `setup()` kördes. 
| NI ELVISmx visar `No supported devices` 	| Kontrollera USB-anslutning, NI MAX och NI-DAQmx-drivrutiner. 


15. Användning utan USB till Boat
När systemet är färdigprogrammerat behöver Boat ESP32 inte vara ansluten till datorn.
Datorn behöver endast vara ansluten till Land ESP32 via USB för att köra tangentbordsstyrningen. Boat ESP32 och dess Setebos-I behöver då få ström från båtens elektroniksystem.
Under utveckling och felsökning rekommenderas dock att Boat också är ansluten via USB så att motorvärden och mottagna kommandon kan följas i Serial Monitor.


16. Nuvarande status
Den trådlösa kommunikationen, tangentbordsstyrningen, motorberäkningarna, accelerationen, retardationen, riktningsbytena och kommunikations-failsafe har tidigare testats i mjukvara.
PWM-integrationen finns i koden, men fullständig verifiering av samtliga fysiska PWM-utgångar och motortester återstår. Dokumentera gärna testresultaten och eventuella ändringar i GPIO-konfigurationen eller motorstyrningen.