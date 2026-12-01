/* Write one PPM per screen, with whichever renderer this was linked to.
 *
 * usage: snap OUT_PREFIX [WIDTH HEIGHT]
 *
 * It opens no pane, launches no model and plays no audio. The two builds,
 * build/snap and build/snap-neuronte, give pictures to set side by side. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <zlib.h>

#include "draw.h"
#include "desktop.h"
#include "scene.h"
#include "soft_raster.h"

#ifdef ZELL_RENDER_NEURONTE
#include "draw_neuronte.h"
#endif

static void png_chunk(FILE *file, const char *type, const unsigned char *data, size_t size)
{
    unsigned char head[8] = {(unsigned char)(size >> 24), (unsigned char)(size >> 16),
                             (unsigned char)(size >> 8), (unsigned char)size,
                             (unsigned char)type[0], (unsigned char)type[1],
                             (unsigned char)type[2], (unsigned char)type[3]};
    uLong crc = crc32(0L, head + 4, 4);
    unsigned char tail[4];

    if (size) crc = crc32(crc, data, (uInt)size);
    tail[0] = (unsigned char)(crc >> 24); tail[1] = (unsigned char)(crc >> 16);
    tail[2] = (unsigned char)(crc >> 8); tail[3] = (unsigned char)crc;
    fwrite(head, 1, sizeof head, file);
    if (size) fwrite(data, 1, size, file);
    fwrite(tail, 1, sizeof tail, file);
}

/* 8-bit RGB PNG: image viewers that cannot read PPM can read this copy. */
static bool write_png(const sr_canvas *canvas, const char *path)
{
    static const unsigned char signature[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    size_t stride = (size_t)canvas->w * 3 + 1, raw_size = stride * (size_t)canvas->h;
    uLongf packed_size = compressBound((uLong)raw_size);
    unsigned char *raw = malloc(raw_size), *packed = malloc(packed_size);
    unsigned char header[13] = {(unsigned char)(canvas->w >> 24), (unsigned char)(canvas->w >> 16),
                                (unsigned char)(canvas->w >> 8), (unsigned char)canvas->w,
                                (unsigned char)(canvas->h >> 24), (unsigned char)(canvas->h >> 16),
                                (unsigned char)(canvas->h >> 8), (unsigned char)canvas->h,
                                8, 2, 0, 0, 0};
    FILE *file = NULL;
    bool ok = false;

    if (raw && packed) {
        for (int y = 0; y < canvas->h; y++) {
            unsigned char *row = raw + (size_t)y * stride;
            *row++ = 0;
            for (int x = 0; x < canvas->w; x++) {
                uint32_t pixel = canvas->px[(size_t)y * (size_t)canvas->w + (size_t)x];
                *row++ = (unsigned char)(pixel >> 16);
                *row++ = (unsigned char)(pixel >> 8);
                *row++ = (unsigned char)pixel;
            }
        }
        if (compress2(packed, &packed_size, raw, (uLong)raw_size, 6) == Z_OK &&
            (file = fopen(path, "wb")) != NULL) {
            fwrite(signature, 1, sizeof signature, file);
            png_chunk(file, "IHDR", header, sizeof header);
            png_chunk(file, "IDAT", packed, packed_size);
            png_chunk(file, "IEND", NULL, 0);
            ok = !ferror(file);
            ok = fclose(file) == 0 && ok;
        }
    }
    free(raw); free(packed);
    return ok;
}

static int shot(zell_scene *scene, sr_canvas *canvas, const char *prefix,
                const char *name)
{
    char path[512], png[512];

    /* Same fit main uses before a frame, so a room shot is the room's rectangle. */
    if(scene->desktop)zell_room_view_identity(scene);
    zell_draw(scene, canvas);
    if (snprintf(path, sizeof path, "%s-%s.ppm", prefix, name) >= (int)sizeof path ||
        !sr_write_ppm(canvas, path)) {
        fprintf(stderr, "snap: cannot write %s-%s.ppm\n", prefix, name);
        return 1;
    }
    snprintf(png, sizeof png, "%s-%s.png", prefix, name);
    if (!write_png(canvas, png)) {
        fprintf(stderr, "snap: cannot write %s\n", png);
        return 1;
    }
    printf("%s\n%s\n", path, png);
    return 0;
}

int main(int argc, char **argv)
{
    int width = argc >= 4 ? atoi(argv[2]) : 640;
    int height = argc >= 4 ? atoi(argv[3]) : 400;
    zell_scene scene;
    sr_canvas canvas;
    int failed = 0;

    if (argc != 2 && argc != 4) {
        fprintf(stderr, "usage: snap OUT_PREFIX [WIDTH HEIGHT]\n");
        return 2;
    }
    if (width < 160 || height < 120 || width > 1600 || height > 1000 ||
        !sr_canvas_init(&canvas, width, height)) {
        fprintf(stderr, "snap: bad size\n");
        return 2;
    }
#ifdef ZELL_RENDER_NEURONTE
    if (!zell_neuronte_open()) {
        fprintf(stderr, "snap: cannot load %s\n", zell_neuronte_weights());
        return 2;
    }
#endif

    zell_scene_init(&scene, width, height);
#ifdef ZELL_RENDER_NEURONTE
    zell_desktop_init(&scene);
#endif
    failed += shot(&scene, &canvas, argv[1], "walk");
    scene.mode=ZELL_MODE_LAUNCHER;
    failed += shot(&scene, &canvas, argv[1], "launcher");

    scene.mode = ZELL_MODE_QUESTION;
    scene.menu_index = 2;
    failed += shot(&scene, &canvas, argv[1], "question");

    scene.mode = ZELL_MODE_TYPE;
    scene.menu_index = 0;
    snprintf(scene.question, sizeof scene.question, "How do I split a pane?");
    scene.question_len = (int)strlen(scene.question);
    failed += shot(&scene, &canvas, argv[1], "type");

    scene.mode = ZELL_MODE_WAIT;
    failed += shot(&scene, &canvas, argv[1], "wait");

    scene.mode = ZELL_MODE_ANSWER;
    snprintf(scene.answerer, sizeof scene.answerer, "Kilix Ask");
    snprintf(scene.answer, sizeof scene.answer,
             "Press Ctrl+Shift+Enter to split the current pane. The new pane "
             "opens beside it with the same working directory. Use "
             "Ctrl+Shift+[ and ] to move between panes, and close one with "
             "Ctrl+Shift+W. 0123456789 {}[]()<>|/\\ ~!@#$%%^&*_+-=");
    failed += shot(&scene, &canvas, argv[1], "answer");

#ifndef ZELL_RENDER_NEURONTE
    /* The soft raster can draw the desktop. Room shots do not need Neuronte. */
    zell_desktop_init(&scene);
#endif
    if(scene.desktop){
        scene.mode=ZELL_MODE_WALK;scene.running=true;scene.direction=ZELL_DIR_RIGHT;scene.step_ticks=8;
        failed+=shot(&scene,&canvas,argv[1],"dash");
        scene.running=false;scene.step_ticks=0;
        scene.x=ZELL_WORLD_W*.865f;scene.y=zell_stations[12].y*ZELL_WORLD_H;
        failed+=shot(&scene,&canvas,argv[1],"shell-switch");
        scene.x=ZELL_WORLD_W*.5f;scene.y=ZELL_WORLD_H*.5f;
        scene.weather_state=1;scene.weather_icon=3;
        strcpy(scene.weather_temperature,"47 F");strcpy(scene.weather_place,"Example location");strcpy(scene.weather_condition,"Rain showers");
        failed+=shot(&scene,&canvas,argv[1],"weather-map");scene.weather_state=0;
        scene.mode=ZELL_MODE_WALK;scene.room=1;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*ZELL_ROOM_ENTRY_Y;
        scene.coding_yolo_ready=true;scene.coding_yolo=false;
        failed+=shot(&scene,&canvas,argv[1],"command-center");
        /* The Mana console with a reading, then partway through its zoom. */
        scene.provider_mana_ready=true;scene.provider_mana[0]=19;scene.provider_mana[1]=52;scene.provider_mana[2]=-2;
        failed+=shot(&scene,&canvas,argv[1],"mana-console");
        scene.station=ZELL_MANA_CONSOLE;scene.menu_index=1;
        scene.zoom_ticks=ZELL_ZOOM_TICKS/2;failed+=shot(&scene,&canvas,argv[1],"mana-zoom-half");
        scene.zoom_ticks=ZELL_ZOOM_TICKS;failed+=shot(&scene,&canvas,argv[1],"mana-zoom-full");
        scene.zoom_ticks=0;scene.station=0;scene.menu_index=0;
        scene.coding_yolo=true;
        failed+=shot(&scene,&canvas,argv[1],"command-center-yolo");
        scene.coding_yolo=false;
        scene.room=2;scene.disk_count=3;scene.disks_ready=true;
        strcpy(scene.disk_labels[0],"nvme0n1p2 /system");scene.disk_used[0]=42;
        strcpy(scene.disk_labels[1],"nvme1n1p1 /work");scene.disk_used[1]=78;
        strcpy(scene.disk_labels[2],"sda1 /archive");scene.disk_used[2]=93;
        failed+=shot(&scene,&canvas,argv[1],"laundry");
        /* Kilix half hidden behind a staff member, then in front of one. */
        scene.room=3;scene.x=ZELL_WORLD_W*.52f;scene.y=ZELL_WORLD_H*.52f;failed+=shot(&scene,&canvas,argv[1],"vault");
        scene.room=4;scene.x=ZELL_WORLD_W*.48f;scene.y=ZELL_WORLD_H*.58f;failed+=shot(&scene,&canvas,argv[1],"workshop");
        scene.room=0;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*.52f;failed+=shot(&scene,&canvas,argv[1],"cave-hatches");
        /* Byte beside the archivist, talking, with Kilix in front of him. */
        zell_byte_reset(&scene.byte,0);
        zell_byte_say(&scene.byte,"Did you know the wall clock syncs over NTP? I checked twice.",0);
        scene.x=zell_byte_places[1].x-40.f;scene.y=zell_byte_places[1].y+30.f;
        failed+=shot(&scene,&canvas,argv[1],"byte");
        scene.byte.active=false;scene.byte.speech[0]=0;
        scene.room=5;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*ZELL_ROOM_ENTRY_Y;failed+=shot(&scene,&canvas,argv[1],"game");
        scene.room=6;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*ZELL_ROOM_ENTRY_Y;failed+=shot(&scene,&canvas,argv[1],"theater");
        scene.room=7;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*ZELL_ROOM_ENTRY_Y;failed+=shot(&scene,&canvas,argv[1],"meditation");
        scene.room=8;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*ZELL_ROOM_ENTRY_Y;failed+=shot(&scene,&canvas,argv[1],"library");
        scene.debug_blocks[0].enabled=true;
        {
            static const char *const names[]={"cave","command","laundry","vault","workshop","game","theater","meditation","library"};
            for(int i=0;i<9;i++){
                char name[32];
                scene.room=i;scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*.62f;
                snprintf(scene.debug_blocks[0].label,sizeof scene.debug_blocks[0].label,"%s",names[i]);
                snprintf(name,sizeof name,"blocks-%s",names[i]);
                failed+=shot(&scene,&canvas,argv[1],name);
            }
        }
        scene.debug_blocks[0].enabled=false;
        /* Kilix at the floor edge of the worker screens. */
        zell_rect wall=zell_command_wall_bounds();
        scene.room=1;scene.x=ZELL_WORLD_W*.25f;scene.y=(float)(wall.y+wall.h+2);failed+=shot(&scene,&canvas,argv[1],"command-behind");
        /* Kilix beside the Key Master, then at the central shell. */
        scene.x=ZELL_WORLD_W*.865f;scene.y=ZELL_WORLD_H*.94f;failed+=shot(&scene,&canvas,argv[1],"command-key-master");
        scene.x=ZELL_WORLD_W*.50f;scene.y=(float)(zell_stations[ZELL_COMMAND_COMPUTER].y*ZELL_WORLD_H)+20.f;failed+=shot(&scene,&canvas,argv[1],"command-computer");
        /* The west tunnel from the landing, then at its lit threshold. */
        scene.y=ZELL_COMMAND_LANDING_Y;scene.direction=ZELL_DIR_LEFT;
        scene.x=ZELL_WORLD_W*.25f;failed+=shot(&scene,&canvas,argv[1],"command-strip");
        scene.x=ZELL_COMMAND_RETURN_X;failed+=shot(&scene,&canvas,argv[1],"command-opening");
        /* The two pane rooms before their helper has painted anything, with
         * two agents' buttons: Kilix has the keys on the way in. */
        zell_panes_test_line("G codex Codex");zell_panes_test_line("G grok Grok");
        zell_panes_enter(&scene,ZELL_ROOM_PANES_LEFT);failed+=shot(&scene,&canvas,argv[1],"panes-left");
        zell_panes_enter(&scene,ZELL_ROOM_PANES_RIGHT);failed+=shot(&scene,&canvas,argv[1],"panes-right");
        /* Pane 2 clicked, so it has the keys and says what it runs; then
         * pane 3 zoomed over the room. */
        {
            zell_rect pane,zoom;
            zell_panes_test_line("T 10 1 vim");
            zell_panes_pane_rect(&scene,1,&pane);
            scene.mouse_valid=true;scene.mouse_click=true;scene.mouse_x=pane.x+4;scene.mouse_y=pane.y+40;
            zell_panes_click(&scene);failed+=shot(&scene,&canvas,argv[1],"panes-typing");
            zell_panes_chrome_button(&scene,2,0,&zoom);
            zell_panes_pane_rect(&scene,2,&pane);
            scene.mouse_click=true;scene.mouse_x=zoom.w?zoom.x+2:pane.x+4;scene.mouse_y=zoom.w?zoom.y+2:pane.y+40;
            zell_panes_click(&scene);
            if(zoom.w)failed+=shot(&scene,&canvas,argv[1],"panes-zoom");
            scene.mouse_valid=false;
            zell_panes_test_reset();
        }
        scene.room=1;scene.direction=ZELL_DIR_RIGHT;
        scene.x=ZELL_WORLD_W*.50f;scene.y=ZELL_WORLD_H*.55f;
        scene.room=0;scene.hp=57;scene.os_health=70;scene.dirty_files=13;scene.update_age_days=3;
        scene.mouse_valid=true;scene.mouse_x=32;scene.mouse_y=50;
        failed+=shot(&scene,&canvas,argv[1],"health-hover");scene.mouse_valid=false;
        {
            /* Floating terminal window, then minimized to the bottom bar. */
            int cols,rows;zell_terminal_cells(&scene,&cols,&rows);
            scene.terminal_width=cols*8;scene.terminal_height=rows*16;
            scene.terminal_pixels=calloc((size_t)scene.terminal_width*(size_t)scene.terminal_height,4);
            if(scene.terminal_pixels){
                for(int i=0;i<scene.terminal_width*scene.terminal_height;i++)scene.terminal_pixels[i]=0xff0b1418u;
                scene.mode=ZELL_MODE_SERVICE;scene.station=2;scene.service_phase=5;
                failed+=shot(&scene,&canvas,argv[1],"terminal-window");
                scene.terminal_minimized=true;scene.mode=ZELL_MODE_WALK;
                failed+=shot(&scene,&canvas,argv[1],"terminal-minimized");
                scene.terminal_minimized=false;free(scene.terminal_pixels);scene.terminal_pixels=NULL;
                scene.terminal_width=scene.terminal_height=0;
            }
        }
        scene.mode=ZELL_MODE_SERVICE;scene.station=4;scene.service_phase=2;
        strcpy(scene.service_title,"YouTube / playlists and creators");
        scene.service_count=5;scene.service_index=1;
        strcpy(scene.service_choices[0],"New content (12)");
        strcpy(scene.service_choices[1],"Refresh followed sources");
        strcpy(scene.service_choices[2],"All recent content");
        strcpy(scene.service_choices[3],"Follow a creator or playlist");
        strcpy(scene.service_choices[4],"Transcripts and jobs");
        failed+=shot(&scene,&canvas,argv[1],"station-menu");
        scene.station=3;scene.service_phase=3;
        strcpy(scene.service_text,"System health report\n\nMemory available: 21.4 GiB\nSystem disk: 186.2 GiB free\nUptime: 4.2 hours\n\nReports stay here in the cave.\nFull interactive tools open in a Kilix tab.");
        failed+=shot(&scene,&canvas,argv[1],"station-report");
        scene.station=9;scene.service_phase=1;
        strcpy(scene.service_title,"Add a note:");
        strcpy(scene.service_text,"Keep a reminder on the cave noticeboard.");
        strcpy(scene.service_input,"Read the new archive entries");
        failed+=shot(&scene,&canvas,argv[1],"station-input");
    }
    sr_canvas_free(&canvas);
#ifdef ZELL_RENDER_NEURONTE
    zell_neuronte_close();
#endif
    return failed ? 1 : 0;
}
