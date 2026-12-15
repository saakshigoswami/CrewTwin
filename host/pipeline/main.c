#include "../../qnx/dsp/dsp_lib.h"
#include "../../qnx/state/state_lib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *prog)
{
    fprintf(stderr, "Usage: %s <input.csv> [--config <crewtwin.conf>] [--log <flight.csv>]\n", prog);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const char *csv_path = argv[1];
    const char *conf_path = "config/crewtwin.conf";
    const char *log_path = NULL;

    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            log_path = argv[++i];
        } else {
            print_usage(argv[0]);
            return 1;
        }
    }

    crewt_config_t cfg;
    if (state_config_load(conf_path, &cfg) != 0) {
        fprintf(stderr, "[host_pipeline] warning: could not load %s, using defaults\n", conf_path);
    }

    FILE *in = fopen(csv_path, "r");
    if (!in) {
        fprintf(stderr, "[host_pipeline] error: cannot open %s\n", csv_path);
        return 1;
    }

    char line[512];
    /* Header row: "timestamp_s,ch1,ch2,..." — use it to size the channel count. A 4-column
     * (Fp1,Fp2,Fz,Pz) file is still accepted; the pipeline then falls back to Pz for alpha. */
    if (fgets(line, sizeof(line), in) == NULL) {
        fprintf(stderr, "[host_pipeline] error: empty CSV\n");
        fclose(in);
        return 1;
    }
    uint32_t file_channels = 0U;
    for (const char *p = line; *p; ++p) {
        if (*p == ',') {
            file_channels++;
        }
    }
    if (file_channels >= 1U && file_channels < cfg.channel_count) {
        fprintf(stderr, "[host_pipeline] note: CSV has %u channels (config %u); using %u\n",
                file_channels, cfg.channel_count, file_channels);
        cfg.channel_count = file_channels;
    }

    FILE *flight_fp = log_path ? state_flight_log_open(log_path) : NULL;

    dsp_ctx_t dsp;
    if (dsp_init(&dsp, cfg.sample_rate_hz, cfg.channel_count, &cfg.quality) != 0) {
        fprintf(stderr, "[host_pipeline] error: dsp_init failed\n");
        fclose(in);
        state_flight_log_close(flight_fp);
        return 1;
    }

    crewt_state_ctx_t state_ctx;
    state_init(&state_ctx, &cfg);

    dsp_features_t feat;
    crewt_state_out_t out;
    uint64_t sample_count = 0;

    while (fgets(line, sizeof(line), in) != NULL) {
        double ts = 0.0;
        float ch[DSP_MAX_CHANNELS] = {0};
        int n = sscanf(line, "%lf,%f,%f,%f,%f,%f,%f", &ts, &ch[0], &ch[1], &ch[2], &ch[3], &ch[4], &ch[5]);
        if (n < 2) {
            continue;
        }
        sample_count++;
        if (dsp_process_sample(&dsp, ch, &feat) == 1) {
            state_update(&state_ctx, &feat, &out);
            printf(
                "t=%6.1fs | state=%-18s | conf=%.2f | D=%5.2f (z=%+5.2f) | "
                "L=%5.2f (z=%+5.2f) | E=%5.2f | blink=%.1f/m%s%s\n",
                out.timestamp_s,
                state_name(out.state),
                out.confidence,
                out.D, out.z_D,
                out.L, out.z_L,
                out.E,
                out.blink_rate_per_min,
                out.long_blink_flag ? " [LONG_BLINK]" : "",
                out.signal_poor ? " [SIGNAL_POOR]" : ""
            );
            if (flight_fp) {
                state_flight_log_write(flight_fp, &out, 0ULL);
            }
        }
    }

    fclose(in);
    state_flight_log_close(flight_fp);
    fprintf(stderr, "[host_pipeline] processed %llu samples\n", (unsigned long long)sample_count);
    return 0;
}
