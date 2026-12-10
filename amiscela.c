#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>

/* Bicchiere graduato disegnato a runtime nelle colonne 0-60: restano 3 pixel
 * liberi prima della linea di separazione (x=64), come a destra dello schermo. */
#define CUP_RIM_Y 10 /* bordo superiore, 2 righe */
#define CUP_WALL_BOTTOM_Y 61 /* ultima riga delle pareti */
#define CUP_BASE_Y 62 /* fondo, 2 righe (62-63) */
#define CUP_ZERO_Y 63 /* livello zero della scala */
#define CUP_LEFT_TOP 22 /* x esterna della parete sinistra, in alto e in basso */
#define CUP_LEFT_BOTTOM 25
#define CUP_RIGHT_TOP 59 /* x esterna della parete destra */
#define CUP_RIGHT_BOTTOM 56
#define CUP_TICK_PITCH 10 /* pixel tra due tacche principali */
#define CUP_TICKS 5
#define CUP_TICK_START 19 /* inizio delle tacche principali */
#define CUP_LABEL_RIGHT 18 /* allineamento a destra di etichette e unita */
#define CUP_UNIT_BASELINE 7

#define OIL_PERCENT_MIN 2
#define OIL_PERCENT_MAX 6

/* Benzina in decilitri. */
#define GASOLINE_DL_MIN 1
#define GASOLINE_DL_MAX 180 /* 18 L: serbatoio Vespa o tanica */
#define GASOLINE_STEP 1 /* pressione breve: 0,1 L */
/* Tenendo premuto: uno scatto al secondo, i primi da 0,5 L e poi da 1 L. */
#define GASOLINE_HOLD_STEP 5
#define GASOLINE_HOLD_STEP_FAST 10
#define GASOLINE_HOLD_SLOW_STEPS 3 /* scatti da 0,5 L prima di passare a 1 L */
#define GASOLINE_HOLD_STEP_MS 1000
/* Se il tasto non manda Repeat (ogni 150 ms) per questo tempo, la ripetizione si ferma. */
#define GASOLINE_HOLD_TIMEOUT_MS 500

/* Fondo scala = step * CUP_TICKS; si sceglie il piu piccolo che contiene il valore. */
/* Massimo: 18 L al 6% = 972 gr, quindi basta il fondo scala da 1 kg. */
static const uint16_t amiscela_scale_steps[] = {10, 20, 50, 100, 200};

typedef struct {
    FuriMessageQueue* event_queue;
    ViewPort* view_port;
    Gui* gui;
    uint16_t gasoline_deciliters;
    uint8_t oil_percent;
} AmiscelaApp;

/* x esterne delle pareti alla riga y: si stringono linearmente verso il basso. */
static int32_t amiscela_wall_left(int32_t y) {
    const int32_t span = CUP_WALL_BOTTOM_Y - CUP_RIM_Y;
    return CUP_LEFT_TOP + ((y - CUP_RIM_Y) * (CUP_LEFT_BOTTOM - CUP_LEFT_TOP) + span / 2) / span;
}

static int32_t amiscela_wall_right(int32_t y) {
    const int32_t span = CUP_WALL_BOTTOM_Y - CUP_RIM_Y;
    return CUP_RIGHT_TOP - ((y - CUP_RIM_Y) * (CUP_RIGHT_TOP - CUP_RIGHT_BOTTOM) + span / 2) / span;
}

static void amiscela_draw_cup(Canvas* canvas, uint16_t oil_grams) {
    uint16_t step = amiscela_scale_steps[COUNT_OF(amiscela_scale_steps) - 1];
    for(size_t i = 0; i < COUNT_OF(amiscela_scale_steps); i++) {
        if(oil_grams <= amiscela_scale_steps[i] * CUP_TICKS) {
            step = amiscela_scale_steps[i];
            break;
        }
    }
    const uint16_t full_scale = step * CUP_TICKS;
    const bool kilograms = step >= 200;

    /* Bicchiere: bordo, pareti da 2 pixel, fondo. */
    const int32_t rim_left = amiscela_wall_left(CUP_RIM_Y) - 1;
    const int32_t rim_right = amiscela_wall_right(CUP_RIM_Y) + 1;
    canvas_draw_box(canvas, rim_left, CUP_RIM_Y, rim_right - rim_left + 1, 2);
    for(int32_t y = CUP_RIM_Y + 2; y <= CUP_WALL_BOTTOM_Y; y++) {
        const int32_t left = amiscela_wall_left(y);
        const int32_t right = amiscela_wall_right(y);
        canvas_draw_line(canvas, left, y, left + 1, y);
        canvas_draw_line(canvas, right - 1, y, right, y);
    }
    const int32_t base_left = amiscela_wall_left(CUP_WALL_BOTTOM_Y);
    const int32_t base_right = amiscela_wall_right(CUP_WALL_BOTTOM_Y);
    canvas_draw_box(canvas, base_left, CUP_BASE_Y, base_right - base_left + 1, 2);

    /* Scala: tacche principali con etichetta, tacche corte a meta intervallo. */
    char label[8];
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t tick = 1; tick <= CUP_TICKS; tick++) {
        const int32_t y = CUP_ZERO_Y - CUP_TICK_PITCH * tick;
        const int32_t half_y = y + CUP_TICK_PITCH / 2;
        canvas_draw_line(canvas, CUP_TICK_START, y, amiscela_wall_left(y) + 4, y);
        canvas_draw_line(
            canvas, amiscela_wall_left(half_y) + 2, half_y, amiscela_wall_left(half_y) + 3, half_y);

        const uint16_t value = step * tick;
        if(!kilograms) {
            snprintf(label, sizeof(label), "%u", value);
        } else if(value % 1000 == 0) {
            snprintf(label, sizeof(label), "%u", value / 1000);
        } else {
            snprintf(label, sizeof(label), "%u.%u", value / 1000, (value % 1000) / 100);
        }
        /* Cifre alte 7 pixel, centrate sulla tacca. */
        canvas_draw_str_aligned(canvas, CUP_LABEL_RIGHT, y + 4, AlignRight, AlignBottom, label);
    }
    canvas_draw_str_aligned(
        canvas, CUP_LABEL_RIGHT, CUP_UNIT_BASELINE, AlignRight, AlignBottom, kilograms ? "kg" : "gr");

    /* Livello dell'olio: superficie piena, poi retino fino al fondo. */
    if(oil_grams == 0) return;
    const int32_t height =
        (oil_grams * CUP_TICK_PITCH * CUP_TICKS + full_scale / 2) / full_scale;
    int32_t surface = CUP_ZERO_Y - height;
    /* Almeno una riga sopra il fondo, altrimenti la superficie si confonde con la base. */
    if(surface > CUP_WALL_BOTTOM_Y - 1) surface = CUP_WALL_BOTTOM_Y - 1;

    for(int32_t y = surface; y < CUP_WALL_BOTTOM_Y; y++) {
        const int32_t left = amiscela_wall_left(y) + 2;
        const int32_t right = amiscela_wall_right(y) - 2;
        if(y == surface) {
            canvas_draw_line(canvas, left, y, right, y);
        } else if(y >= surface + 2) {
            for(int32_t x = left; x <= right; x++) {
                if(((x + y) & 1) == 0) canvas_draw_dot(canvas, x, y);
            }
        }
    }
}

static void amiscela_draw_callback(Canvas* canvas, void* context) {
    AmiscelaApp* app = context;
    char liters_text[16];
    char percent_text[8];
    char ratio_text[8];
    char grams_text[20];
    char ml_text[12];
    const uint16_t oil_ml = app->gasoline_deciliters * app->oil_percent;
    /* Densita media adottata per olio da miscela: 0,90 g/ml. */
    const uint16_t oil_grams = (oil_ml * 90 + 50) / 100;
    /* Rapporto benzina:olio arrotondato, es. 3% -> 1:33. */
    const uint8_t ratio = (100 + app->oil_percent / 2) / app->oil_percent;

    canvas_clear(canvas);
    amiscela_draw_cup(canvas, oil_grams);

    snprintf(
        liters_text,
        sizeof(liters_text),
        "< %u.%u L >",
        app->gasoline_deciliters / 10,
        app->gasoline_deciliters % 10);
    snprintf(percent_text, sizeof(percent_text), "%u%%", app->oil_percent);
    snprintf(ratio_text, sizeof(ratio_text), "1:%u", ratio);
    snprintf(grams_text, sizeof(grams_text), "Olio %u gr", oil_grams);
    snprintf(ml_text, sizeof(ml_text), "%u ml", oil_ml);

    /* Benzina. */
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 94, 9, AlignCenter, AlignBottom, "Benzina");
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 94, 20, AlignCenter, AlignBottom, liters_text);

    /* Miscela: frecce su/giu accanto a percentuale e rapporto, centrati insieme. */
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 94, 30, AlignCenter, AlignBottom, "Miscela");

    const int32_t arrows_width = 9;
    const int32_t gap = 3;
    canvas_set_font(canvas, FontPrimary);
    const int32_t percent_width = canvas_string_width(canvas, percent_text);
    canvas_set_font(canvas, FontSecondary);
    const int32_t ratio_width = canvas_string_width(canvas, ratio_text);
    int32_t x = 94 - (arrows_width + gap + percent_width + gap + ratio_width) / 2;

    canvas_draw_line(canvas, x + 2, 33, x + 2, 40); /* su */
    canvas_draw_line(canvas, x, 35, x + 2, 33);
    canvas_draw_line(canvas, x + 2, 33, x + 4, 35);
    canvas_draw_line(canvas, x + 6, 33, x + 6, 40); /* giu */
    canvas_draw_line(canvas, x + 4, 38, x + 6, 40);
    canvas_draw_line(canvas, x + 6, 40, x + 8, 38);
    x += arrows_width + gap;

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, x, 41, AlignLeft, AlignBottom, percent_text);
    x += percent_width + gap;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, x, 41, AlignLeft, AlignBottom, ratio_text);

    /* Risultato, separato e in evidenza. */
    canvas_draw_line(canvas, 64, 44, 124, 44);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 94, 54, AlignCenter, AlignBottom, grams_text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 94, 63, AlignCenter, AlignBottom, ml_text);
}

static void amiscela_input_callback(InputEvent* input_event, void* context) {
    FuriMessageQueue* event_queue = context;
    furi_message_queue_put(event_queue, input_event, FuriWaitForever);
}

/* Porta la benzina al multiplo di step_dl successivo (direction +1) o precedente (-1).
 * Con step 1 e un normale +/-0,1 L; con 5 o 10 aggancia i valori tondi:
 * 1.3 -> 1.5 -> 2.0 (0,5 L), 2.5 -> 3.0 -> 4.0 (1 L). */
static void amiscela_step_gasoline(AmiscelaApp* app, int32_t direction, int32_t step_dl) {
    const int32_t current = app->gasoline_deciliters; /* sempre >= GASOLINE_DL_MIN (1) */
    int32_t value = direction > 0 ? (current / step_dl + 1) * step_dl :
                                    ((current - 1) / step_dl) * step_dl;
    if(value < GASOLINE_DL_MIN) value = GASOLINE_DL_MIN;
    if(value > GASOLINE_DL_MAX) value = GASOLINE_DL_MAX;
    app->gasoline_deciliters = value;
    view_port_update(app->view_port);
}

int32_t amiscela_app(void* context) {
    UNUSED(context);

    AmiscelaApp app = {0};
    app.gasoline_deciliters = 10;
    app.oil_percent = 3;
    app.event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app.view_port = view_port_alloc();

    view_port_draw_callback_set(app.view_port, amiscela_draw_callback, &app);
    view_port_input_callback_set(app.view_port, amiscela_input_callback, app.event_queue);

    app.gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app.gui, app.view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;

    /* Ripetizione tenendo premuto <- / ->: il ritmo lo decide l'app (un passo ogni
     * GASOLINE_HOLD_STEP_MS), i Repeat del firmware servono solo a sapere che il
     * tasto e ancora premuto. hold_direction: +1 / -1, 0 = nessuna ripetizione. */
    int32_t hold_direction = 0;
    uint32_t hold_steps = 0; /* scatti gia fatti in questa pressione */
    InputKey hold_key = InputKeyMAX;
    uint32_t hold_next_tick = 0;
    uint32_t hold_seen_tick = 0;

    while(running) {
        uint32_t timeout = FuriWaitForever;
        if(hold_direction != 0) {
            const int32_t remaining = (int32_t)(hold_next_tick - furi_get_tick());
            timeout = remaining > 0 ? (uint32_t)remaining : 0;
        }

        const FuriStatus status = furi_message_queue_get(app.event_queue, &event, timeout);
        if(status == FuriStatusErrorTimeout || status == FuriStatusErrorResource) {
            /* Nessun evento entro il prossimo passo: avanza, se il tasto e ancora premuto. */
            if(hold_direction == 0) continue;
            if(furi_get_tick() - hold_seen_tick > furi_ms_to_ticks(GASOLINE_HOLD_TIMEOUT_MS)) {
                hold_direction = 0;
                hold_key = InputKeyMAX;
                continue;
            }
            const int32_t step = hold_steps < GASOLINE_HOLD_SLOW_STEPS ? GASOLINE_HOLD_STEP :
                                                                         GASOLINE_HOLD_STEP_FAST;
            amiscela_step_gasoline(&app, hold_direction, step);
            hold_steps++;
            hold_next_tick += furi_ms_to_ticks(GASOLINE_HOLD_STEP_MS);
            continue;
        }
        if(status != FuriStatusOk) break;

        const bool horizontal = event.key == InputKeyRight || event.key == InputKeyLeft;
        const int32_t direction = event.key == InputKeyRight ? 1 : -1;

        if(event.key == InputKeyBack && event.type == InputTypeShort) {
            running = false;
        } else if(horizontal && event.type == InputTypeShort) {
            amiscela_step_gasoline(&app, direction, GASOLINE_STEP);
        } else if(horizontal && event.type == InputTypeLong) {
            /* Inizio ripetizione: primo scatto subito, poi uno ogni GASOLINE_HOLD_STEP_MS. */
            amiscela_step_gasoline(&app, direction, GASOLINE_HOLD_STEP);
            hold_steps = 1;
            hold_direction = direction;
            hold_key = event.key;
            hold_seen_tick = furi_get_tick();
            hold_next_tick = hold_seen_tick + furi_ms_to_ticks(GASOLINE_HOLD_STEP_MS);
        } else if(event.type == InputTypeRepeat && event.key == hold_key) {
            hold_seen_tick = furi_get_tick();
        } else if(event.type == InputTypeRelease && event.key == hold_key) {
            hold_direction = 0;
            hold_key = InputKeyMAX;
        } else if(event.key == InputKeyUp && event.type == InputTypeShort) {
            if(app.oil_percent < OIL_PERCENT_MAX) app.oil_percent++;
            view_port_update(app.view_port);
        } else if(event.key == InputKeyDown && event.type == InputTypeShort) {
            if(app.oil_percent > OIL_PERCENT_MIN) app.oil_percent--;
            view_port_update(app.view_port);
        }
    }

    gui_remove_view_port(app.gui, app.view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app.view_port);
    furi_message_queue_free(app.event_queue);

    return 0;
}
