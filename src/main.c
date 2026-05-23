#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/eeprom.h> 
#include <stdio.h>
#include <stdlib.h>
#include <string.h> //am adaugat pentru stringuri

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

//macro urile pentru fiecare pin
#define LED_BLUE_PIN    PB0
#define LED_GREEN_PIN   PB1
#define LED_RED_PIN     PB2

#define BTN_START_PIN   PC0
#define BTN_TOP_PIN     PD2
#define BTN_MID_PIN     PD3
#define BTN_BOT_PIN     PD4

#define BUZZER_PIN      PD5

//variabilele locale
volatile uint32_t g_uptime_ms = 0;

volatile uint8_t flag_start_short = 0;
volatile uint8_t flag_start_long = 0;
volatile uint8_t flag_btn_top = 0;
volatile uint8_t flag_btn_mid = 0;
volatile uint8_t flag_btn_bot = 0;

uint32_t last_start_press = 0;
uint32_t last_top_press = 0;
uint32_t last_mid_press = 0;
uint32_t last_bot_press = 0;

//matricele pentru tinut minte cel mai mare scorul + numele
uint32_t high_scores[6];
char high_score_names[6][4]; //6 jocuri + numele format din 3 + terminalul din terminal '\0'

//uptime timer2(dint lab)
ISR(TIMER2_COMPA_vect) {
    g_uptime_ms++;
}

uint32_t millis() {
    uint32_t t;
    uint8_t sreg = SREG;
    cli();
    t = g_uptime_ms;
    SREG = sreg;
    return t;
}

//utilaje si debouncing
void wait_ms(uint32_t ms) {
    uint32_t start = millis();
    while (millis() - start < ms);
}

void leds_off() {
    PORTB &= ~((1 << LED_BLUE_PIN) | (1 << LED_GREEN_PIN) | (1 << LED_RED_PIN));
}

void clear_button_flags() {
    flag_btn_top = 0; flag_btn_mid = 0; flag_btn_bot = 0;
    flag_start_short = 0; flag_start_long = 0;
}

//intreruperi butoane(din lab)
ISR(INT0_vect) {
    if (millis() - last_top_press > 50) {
        flag_btn_top = 1; last_top_press = millis();
    }
}

ISR(INT1_vect) {
    if (millis() - last_mid_press > 50) {
        flag_btn_mid = 1; last_mid_press = millis();
    }
}

ISR(PCINT2_vect) {
    if (!(PIND & (1 << BTN_BOT_PIN))) { 
        if (millis() - last_bot_press > 50) {
            flag_btn_bot = 1; last_bot_press = millis();
        }
    }
}

ISR(PCINT1_vect) {
    if (!(PINC & (1 << BTN_START_PIN))) { 
        if (millis() - last_start_press > 200) {
            last_start_press = millis();
        }
    } else { 
        uint32_t duration = millis() - last_start_press;
        if (duration > 50 && duration < 800) {
            flag_start_short = 1;
            last_start_press = millis();
        } else if (duration >= 800 && duration < 5000) {
            flag_start_long = 1;
            last_start_press = millis();
        }
    }
}

//buzzer(luat din laborator)
void buzzer_start(uint16_t freq) {
    if (freq == 0) return;
    OCR0A = (15625UL / (2 * freq)) - 1;
    TCCR0A = (1 << COM0B0) | (1 << WGM01); 
    TCCR0B = (1 << CS02) | (1 << CS00); 
}

void buzzer_stop() {
    TCCR0A = 0; TCCR0B = 0; PORTD &= ~(1 << BUZZER_PIN);
}

void beep(uint16_t freq, uint16_t duration_ms) {
    buzzer_start(freq);
    wait_ms(duration_ms);
    buzzer_stop();
}

//usart ul este pentru printf, luat din laborator
static int _usart0_putchar(char c, FILE *stream) {
    if (c == '\n') _usart0_putchar('\r', stream);
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = c;
    return 0;
}
static FILE USART0_stdout = FDEV_SETUP_STREAM(_usart0_putchar, NULL, _FDEV_SETUP_WRITE);

//introducere nume
void enter_name(uint8_t game_idx) {
    char new_name[4] = "AAA";
    uint8_t char_idx = 0;
    uint8_t update_display = 1; //verificare modificare
    printf("\n, felicitari, ai depasit recordul.Introduce numele tau, doar primele 3 lintere:\n");
    beep(1500, 100); wait_ms(100); beep(2000, 200);
    clear_button_flags();
    
    while (char_idx < 3) {
        
        // Trimitem textul DOAR dacă s-a apăsat un buton (sau la început)
        if (update_display == 1) {
            printf("Editare: %c%c%c  (Litera %d/3) [TOP=+, BOT=-, MID=OK]\n", 
                   new_name[0], new_name[1], new_name[2], char_idx + 1);
            update_display = 0; // Oprim printarea până la următoarea apăsare
        }
        
        wait_ms(50); // Mică latență pentru stabilitatea procesorului
        
        if (flag_btn_top) {
            flag_btn_top = 0;
            new_name[char_idx]++;
            if (new_name[char_idx] > 'Z') new_name[char_idx] = 'A';
            beep(900, 40);
            update_display = 1; // S-a schimbat o literă, dăm comandă să printeze
        }
        
        if (flag_btn_bot) {
            flag_btn_bot = 0;
            new_name[char_idx]--;
            if (new_name[char_idx] < 'A') new_name[char_idx] = 'Z';
            beep(700, 40);
            update_display = 1; // S-a schimbat o literă, dăm comandă să printeze
        }
        
        if (flag_btn_mid) {
            flag_btn_mid = 0;
            char_idx++;
            beep(1300, 80);
            update_display = 1; // Trecem la litera următoare, dăm comandă să printeze
            wait_ms(300); // Evităm înregistrarea dublă la apăsare
        }
    }
    new_name[3] = '\0';
    
    // Salvare în memoria RAM
    strcpy(high_score_names[game_idx], new_name);
    // Salvare permanentă bloc în EEPROM
    eeprom_update_block(&high_score_names[game_idx], (void*)(game_idx * 8 + 4), 4);
    
    printf("Record asigurat pentru: %s!\n", new_name);
}

//initializare hardware, luata din laburi
void hardware_init() {
    DDRB |= (1 << LED_BLUE_PIN) | (1 << LED_GREEN_PIN) | (1 << LED_RED_PIN);
    DDRD |= (1 << BUZZER_PIN);
    
    DDRC &= ~(1 << BTN_START_PIN); PORTC |= (1 << BTN_START_PIN);
    DDRD &= ~((1 << BTN_TOP_PIN) | (1 << BTN_MID_PIN) | (1 << BTN_BOT_PIN));
    PORTD |= ((1 << BTN_TOP_PIN) | (1 << BTN_MID_PIN) | (1 << BTN_BOT_PIN));

    uint16_t ubrr = (F_CPU / 16 / 9600) - 1;
    UBRR0H = (uint8_t)(ubrr >> 8); UBRR0L = (uint8_t)ubrr;
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);
    UCSR0C = (1 << USBS0) | (3 << UCSZ00);
    stdout = &USART0_stdout;

    TCCR2A = (1 << WGM21); TCCR2B = (1 << CS22); OCR2A = 249; TIMSK2 = (1 << OCIE2A);

    EICRA |= (1 << ISC01) | (1 << ISC11); 
    EIMSK |= (1 << INT0) | (1 << INT1);
    PCICR |= (1 << PCIE1) | (1 << PCIE2); 
    PCMSK1 |= (1 << PCINT8); PCMSK2 |= (1 << PCINT20); 

    //incarcare eprom(ceea ce am facut diferit)
    for (uint8_t i = 0; i < 6; i++) {
        high_scores[i] = eeprom_read_dword((uint32_t*)(i * 8));
        eeprom_read_block(&high_score_names[i], (void*)(i * 8 + 4), 4);
        
        if (high_scores[i] == 0xFFFFFFFF) {
            if (i == 0 || i == 1 || i == 3 || i == 4) {
                high_scores[i] = 9999; 
            } else {
                high_scores[i] = 0;    
            }
            strcpy(high_score_names[i], "AAA");
            
            eeprom_update_dword((uint32_t*)(i * 8), high_scores[i]);
            eeprom_update_block(&high_score_names[i], (void*)(i * 8 + 4), 4);
        }
    }
    sei(); 
}

//primul joc, de reflex pur
void play_game_1() {
    printf("\n--- JOC 1: Reflex Pur ---\nFii pe faza...\n");
    leds_off(); clear_button_flags();
    wait_ms(1000 + (rand() % 3000)); 
    
    if (flag_btn_top || flag_btn_mid || flag_btn_bot) {
        printf("Prea devreme! Ai ratat.\n"); beep(200, 500); return;
    }
    PORTB |= (1 << LED_BLUE_PIN); 
    uint32_t start_time = millis();
    
    while (!flag_btn_top && !flag_btn_mid && !flag_btn_bot && !flag_start_long); 
    if (flag_start_long) return; 
    
    uint32_t reaction_time = millis() - start_time;
    leds_off();
    printf("Timp de reactie: %lu ms\n", reaction_time);
    
    if (reaction_time < high_scores[0]) {
        high_scores[0] = reaction_time;
        eeprom_update_dword((uint32_t*)0, reaction_time);
        enter_name(0); // Lansăm configurarea numelui
    } else {
        printf("Record actual: %lu ms (%s)\n", high_scores[0], high_score_names[0]);
        beep(1000, 200);
    }
}

//jocul 2, bot vs top(multiplayer)
void play_game_2() {
    printf("\n--- JOC 2: Duel ---\nTop vs Bot. Asteptati lumina Verde!\n");
    leds_off(); clear_button_flags();
    wait_ms(2000 + (rand() % 3000)); 
    
    PORTB |= (1 << LED_GREEN_PIN);
    uint32_t start_time = millis();
    while (!flag_btn_top && !flag_btn_bot && !flag_start_long);
    if (flag_start_long) return;
    
    uint32_t reaction_time = millis() - start_time;
    leds_off();
    
    if (flag_btn_top) { printf("Jucatorul 1 (TOP) a castigat!\n"); }
    else if (flag_btn_bot) { printf("Jucatorul 2 (BOT) a castigat!\n"); }
    
    printf("Timp duel: %lu ms\n", reaction_time);
    if (reaction_time < high_scores[1]) {
        high_scores[1] = reaction_time;
        eeprom_update_dword((uint32_t*)8, reaction_time);
        enter_name(1);
    } else {
        printf("Cel mai rapid duel: %lu ms de %s\n", high_scores[1], high_score_names[1]);
        beep(800, 200);
    }
}

//joc 3, repetare secventa
void play_game_3() {
    printf("\n--- JOC 3: Memorie ---\nRepeta secventa!\n");
    uint8_t seq[15];
    uint8_t level = 1;
    uint8_t game_over = 0;
    
    while (level <= 15) {
        seq[level - 1] = (rand() % 3); 
        for (uint8_t i = 0; i < level; i++) {
            leds_off(); wait_ms(300);
            if (seq[i] == 0) { PORTB |= (1 << LED_BLUE_PIN); beep(800, 300); }
            if (seq[i] == 1) { PORTB |= (1 << LED_GREEN_PIN); beep(1000, 300); }
            if (seq[i] == 2) { PORTB |= (1 << LED_RED_PIN); beep(1200, 300); }
        }
        leds_off();
        
        for (uint8_t i = 0; i < level; i++) {
            clear_button_flags();
            uint32_t t0 = millis();
            uint8_t pressed = 255;
            
            while (millis() - t0 < 3000) { 
                if (flag_btn_top) { pressed = 0; break; }
                if (flag_btn_mid) { pressed = 1; break; }
                if (flag_btn_bot) { pressed = 2; break; }
                if (flag_start_long) return;
            }
            
            if (pressed == 255 || pressed != seq[i]) {
                printf("Gresit! Ai pierdut la nivelul %d.\n", level);
                beep(200, 800); game_over = 1; break;
            } else {
                if (pressed == 0) PORTB |= (1 << LED_BLUE_PIN);
                if (pressed == 1) PORTB |= (1 << LED_GREEN_PIN);
                if (pressed == 2) PORTB |= (1 << LED_RED_PIN);
                beep(1500, 100); leds_off();
            }
        }
        if (game_over) break;
        printf("Nivel %d complet!\n", level);
        wait_ms(800); level++;
    }
    
    uint32_t final_level = level - 1;
    if (final_level > high_scores[2]) {
        high_scores[2] = final_level;
        eeprom_update_dword((uint32_t*)16, final_level);
        enter_name(2);
    } else {
        printf("Record actual: Nivel %lu (%s)\n", high_scores[2], high_score_names[2]);
    }
}

//joc 4, atentie selectiva(apasam doar la beep)
void play_game_4() {
    printf("\n--- JOC 4: Atentie Selectiva ---\nApesi TOP doar la BEEP!\n");
    leds_off(); clear_button_flags();
    wait_ms(1500 + (rand() % 2500));
    
    uint8_t is_trap = (rand() % 2 == 0); 
    PORTB |= (1 << LED_BLUE_PIN);
    if (!is_trap) buzzer_start(1500); 
    
    uint32_t start_time = millis();
    while ((millis() - start_time) < 1500) { if (flag_btn_top) break; }
    buzzer_stop(); leds_off();
    
    if (is_trap && flag_btn_top) { printf("CAPCANA! Ai apasat.\n"); beep(200, 500); }
    else if (!is_trap && flag_btn_top) {
        uint32_t reaction_time = millis() - start_time;
        printf("Corect! Timp: %lu ms\n", reaction_time); 
        if (reaction_time < high_scores[3]) {
            high_scores[3] = reaction_time;
            eeprom_update_dword((uint32_t*)24, reaction_time);
            enter_name(3);
        } else {
            printf("Record: %lu ms (%s)\n", high_scores[3], high_score_names[3]);
        }
    } else if (!is_trap && !flag_btn_top) { printf("Prea lent!\n"); beep(200, 500); }
    else { printf("Bravo, ai evitat capcana!\n"); beep(800, 200); }
}

//joc 5, raspuns la lumina, nu la textul care apare pe ecran
void play_game_5() {
    printf("\n--- JOC 5: Stroop Test ---\nRaspunde la LUMINĂ, ignora TEXTUL!\n");
    leds_off(); clear_button_flags();
    wait_ms(1500 + rand() % 2000);
    
    const char* culori_text[] = {"ALBASTRU", "VERDE", "ROSU"};
    uint8_t text_idx = rand() % 3;
    uint8_t led_idx = rand() % 3; 
    
    printf("\n>>>  %s  <<<\n\n", culori_text[text_idx]);
    if (led_idx == 0) PORTB |= (1 << LED_BLUE_PIN);
    if (led_idx == 1) PORTB |= (1 << LED_GREEN_PIN);
    if (led_idx == 2) PORTB |= (1 << LED_RED_PIN);
    
    uint32_t t0 = millis();
    uint8_t pressed = 255;
    while (millis() - t0 < 2000) {
        if (flag_btn_top) { pressed = 0; break; }
        if (flag_btn_mid) { pressed = 1; break; }
        if (flag_btn_bot) { pressed = 2; break; }
        if (flag_start_long) return;
    }
    leds_off();
    
    if (pressed == led_idx) {
        uint32_t reaction_time = millis() - t0;
        printf("Corect! Timp: %lu ms\n", reaction_time); 
        if (reaction_time < high_scores[4]) {
            high_scores[4] = reaction_time;
            eeprom_update_dword((uint32_t*)32, reaction_time);
            enter_name(4);
        } else {
            printf("Record: %lu ms (%s)\n", high_scores[4], high_score_names[4]);
        }
    } else { printf("Gresit sau prea lent!\n"); beep(200, 800); }
}

//joc de viteza(cel mai greu)
void play_game_6() {
    printf("\n--- JOC 6: Survival ---\nLoveste viteza!\n");
    uint16_t time_limit = 1200; uint16_t score = 0;
    
    while (1) {
        leds_off(); clear_button_flags();
        wait_ms(400 + rand() % 800);
        uint8_t led_idx = rand() % 3;
        if (led_idx == 0) PORTB |= (1 << LED_BLUE_PIN);
        if (led_idx == 1) PORTB |= (1 << LED_GREEN_PIN);
        if (led_idx == 2) PORTB |= (1 << LED_RED_PIN);
        
        uint32_t t0 = millis(); uint8_t pressed = 255;
        while (millis() - t0 < time_limit) {
            if (flag_btn_top) { pressed = 0; break; }
            if (flag_btn_mid) { pressed = 1; break; }
            if (flag_btn_bot) { pressed = 2; break; }
            if (flag_start_long) return;
        }
        leds_off();
        
        if (pressed == led_idx) {
            score++;
            time_limit = (time_limit * 85) / 100;
            if (time_limit < 200) time_limit = 200;
            beep(1500, 50);
        } else {
            printf("GAME OVER! Scor: %d puncte.\n", score);
            if (score > high_scores[5]) {
                high_scores[5] = score;
                eeprom_update_dword((uint32_t*)40, score);
                enter_name(5);
            } else {
                printf("Record actual: %lu puncte (%s)\n", high_scores[5], high_score_names[5]);
                beep(200, 800);
            }
            return;
        }
    }
}

//meniu principal
int main() {
    hardware_init();
    uint8_t current_game = 1;
    printf("Verificare ca merge\n");

    while (1) {
        leds_off();
        if (current_game == 1) PORTB |= (1 << LED_BLUE_PIN);
        if (current_game == 2) PORTB |= (1 << LED_GREEN_PIN);
        if (current_game == 3) PORTB |= (1 << LED_RED_PIN);
        if (current_game == 4) PORTB |= ((1 << LED_BLUE_PIN) | (1 << LED_GREEN_PIN));
        if (current_game == 5) PORTB |= ((1 << LED_GREEN_PIN) | (1 << LED_RED_PIN));
        if (current_game == 6) PORTB |= ((1 << LED_BLUE_PIN) | (1 << LED_GREEN_PIN) | (1 << LED_RED_PIN));

        if (flag_start_short) {
            flag_start_short = 0;
            current_game++;
            if (current_game > 6) current_game = 1;
            
            printf("Selectat: Jocul %d", current_game);
            uint8_t idx = current_game - 1;
            
            //afisare dinamica pentru cel mai tare la fiecare joc
            if (current_game == 1 || current_game == 2 || current_game == 4 || current_game == 5) {
                if (high_scores[idx] == 9999) printf(" [Nespecificat]\n");
                else printf(" [Record: %lu ms de la %s]\n", high_scores[idx], high_score_names[idx]);
            } else if (current_game == 3) {
                printf(" [Record: Nivel %lu de la %s]\n", high_scores[2], high_score_names[2]);
            } else if (current_game == 6) {
                printf(" [Record: %lu Pct de la %s]\n", high_scores[5], high_score_names[5]);
            }
        }

        if (flag_start_long) {
            flag_start_long = 0;
            srand(millis()); 
            beep(2000, 500); 
            
            switch (current_game) {
                case 1: play_game_1(); break;
                case 2: play_game_2(); break;
                case 3: play_game_3(); break;
                case 4: play_game_4(); break;
                case 5: play_game_5(); break;
                case 6: play_game_6(); break;
            }
            printf("\nInapoi in Meniu.\n");
            clear_button_flags();
        }
    }
    return 0;
}