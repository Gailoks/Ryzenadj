// SPDX-License-Identifier: GPL-2.0
/* Copyright (C) 2018-2019 Jiaxun Yang <jiaxun.yang@flygoat.com> */
/* Ryzen NB SMU Service Request Tool */
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include "lib/ryzenadj.h"
#include "lib/adjust_status.h"
#include "argparse.h"

#define STRINGIFY2(X) #X
#define STRINGIFY(X) STRINGIFY2(X)
#define VERSION STRINGIFY(RYZENADJ_REVISION_VER) "." STRINGIFY(RYZENADJ_MAJOR_VER) "." STRINGIFY(RYZENADJ_MINIOR_VER)
#define LENGTH(A) (sizeof(A) / sizeof((A)[0]))

typedef float (CALL *getter_fn)(ryzen_access);
struct setting {
	const char *parameter, *name, *label, *unit, *raw_unit;
	unsigned divisor;
	int (CALL *set)(ryzen_access, uint32_t);
	int (CALL *enable)(ryzen_access);
	getter_fn get;
	struct argparse_u32 arg;
	int enabled, rc;
	enum adjust_status status;
	float readback;
};

/* Keep upstream application order and option spellings. Readback is enabled
 * only where the corresponding getter can describe the requested quantity. */
#define SETTINGS(U, B) \
	U(stapm_limit, 'a', "stapm-limit", "STAPM LIMIT", "mW", "W", 1000, get_stapm_limit, 0, "Sustained Power Limit (mW)") \
	U(fast_limit, 'b', "fast-limit", "PPT LIMIT FAST", "mW", "W", 1000, get_fast_limit, 0, "Actual Power Limit (mW)") \
	U(slow_limit, 'c', "slow-limit", "PPT LIMIT SLOW", "mW", "W", 1000, get_slow_limit, 0, "Average Power Limit (mW)") \
	U(slow_time, 'd', "slow-time", "SlowPPTTimeConst", "s", "s", 1, get_slow_time, 0, "Slow PPT Constant Time (s)") \
	U(stapm_time, 'e', "stapm-time", "StapmTimeConst", "s", "s", 1, get_stapm_time, 0, "STAPM constant time (s)") \
	U(tctl_temp, 'f', "tctl-temp", "THM LIMIT CORE", "degC", "degC", 1, get_tctl_temp, 0, "Tctl Temperature Limit (degree C)") \
	U(vrm_current, 'g', "vrm-current", "TDC LIMIT VDD", "mA", "mA", 1, NULL, 0, "VRM Current Limit (mA)") \
	U(vrmsoc_current, 'j', "vrmsoc-current", "TDC LIMIT SOC", "mA", "mA", 1, NULL, 0, "VRM SoC Current Limit (mA)") \
	U(vrmgfx_current, 0, "vrmgfx-current", "TDC LIMIT GFX", "mA", "mA", 1, NULL, 0, "VRM GFX Current Limit (mA)") \
	U(vrmcvip_current, 0, "vrmcvip-current", "TDC LIMIT CVIP", "mA", "mA", 1, NULL, 0, "VRM CVIP Current Limit (mA)") \
	U(vrmmax_current, 'k', "vrmmax-current", "EDC LIMIT VDD", "mA", "mA", 1, NULL, 0, "VRM Maximum Current Limit (mA)") \
	U(vrmsocmax_current, 'l', "vrmsocmax-current", "EDC LIMIT SOC", "mA", "mA", 1, NULL, 0, "VRM SoC Maximum Current Limit (mA)") \
	U(vrmgfxmax_current, 0, "vrmgfxmax_current", "EDC LIMIT GFX", "mA", "mA", 1, NULL, 0, "VRM GFX Maximum Current Limit (mA)") \
	U(psi0_current, 'm', "psi0-current", "PSI0 VDD", "mA", "mA", 1, NULL, 0, "PSI0 VDD Current Limit (mA)") \
	U(psi3cpu_current, 0, "psi3cpu_current", "PSI3 CPU", "mA", "mA", 1, NULL, 0, "PSI3 CPU Current Limit (mA)") \
	U(psi0soc_current, 'n', "psi0soc-current", "PSI0 SOC", "mA", "mA", 1, NULL, 0, "PSI0 SoC Current Limit (mA)") \
	U(psi3gfx_current, 0, "psi3gfx_current", "PSI3 GFX", "mA", "mA", 1, NULL, 0, "PSI3 GFX Current Limit (mA)") \
	U(max_socclk_freq, 'o', "max-socclk-frequency", "Max SoC clock", "MHz", "MHz", 1, NULL, 0, "Maximum SoC Clock Frequency (MHz)") \
	U(min_socclk_freq, 'p', "min-socclk-frequency", "Min SoC clock", "MHz", "MHz", 1, NULL, 0, "Minimum SoC Clock Frequency (MHz)") \
	U(max_fclk_freq, 'q', "max-fclk-frequency", "Max FCLK", "MHz", "MHz", 1, NULL, 0, "Maximum FCLK Frequency (MHz)") \
	U(min_fclk_freq, 'r', "min-fclk-frequency", "Min FCLK", "MHz", "MHz", 1, NULL, 0, "Minimum FCLK Frequency (MHz)") \
	U(max_vcn, 's', "max-vcn", "Max VCN", "MHz", "MHz", 1, NULL, 0, "Maximum Video Core Next Clock (MHz)") \
	U(min_vcn, 't', "min-vcn", "Min VCN", "MHz", "MHz", 1, NULL, 0, "Minimum Video Core Next Clock (MHz)") \
	U(max_lclk, 'u', "max-lclk", "Max LCLK", "MHz", "MHz", 1, NULL, 0, "Maximum Data Launch Clock (MHz)") \
	U(min_lclk, 'v', "min-lclk", "Min LCLK", "MHz", "MHz", 1, NULL, 0, "Minimum Data Launch Clock (MHz)") \
	U(max_gfxclk_freq, 'w', "max-gfxclk", "Max GFX clock", "MHz", "MHz", 1, NULL, 0, "Maximum GFX Clock (MHz)") \
	U(min_gfxclk_freq, 'x', "min-gfxclk", "Min GFX clock", "MHz", "MHz", 1, NULL, 0, "Minimum GFX Clock (MHz)") \
	U(prochot_deassertion_ramp, 'y', "prochot-deassertion-ramp", "PROCHOT ramp", "raw", "raw", 1, NULL, 0, "Ramp after PROCHOT deasserts (higher value tightens limits)") \
	U(apu_skin_temp_limit, 0, "apu-skin-temp", "STT LIMIT APU", "degC", "degC", 1, NULL, 0, "APU Skin Temperature Limit (degree C)") \
	U(dgpu_skin_temp_limit, 0, "dgpu-skin-temp", "STT LIMIT dGPU", "degC", "degC", 1, NULL, 0, "dGPU Skin Temperature Limit (degree C)") \
	U(apu_slow_limit, 0, "apu-slow-limit", "PPT LIMIT APU", "mW", "W", 1000, NULL, 0, "APU PPT Slow Power Limit for A+A dGPU (mW)") \
	U(skin_temp_power_limit, 0, "skin-temp-limit", "Skin Temperature Power Limit", "mW", "W", 1000, NULL, 0, "Skin Temperature Power Limit (mW)") \
	U(gfx_clk, 0, "gfx-clk", "Forced GFX clock", "MHz", "MHz", 1, NULL, 0, "Forced Clock Speed (MHz, Renoir Only)") \
	U(oc_clk, 0, "oc-clk", "Forced Core clock", "MHz", "MHz", 1, NULL, 0, "Forced Core Clock Speed (MHz, Renoir and up)") \
	U(oc_volt, 0, "oc-volt", "Forced Core VID", "VID code", "VID code", 1, NULL, 0, "Forced Core VID code: (1.55 - desired voltage) / 0.00625") \
	B(power_saving, "power-saving", "Improve power efficiency (device-dependent)") \
	B(max_performance, "max-performance", "Improve performance (device-dependent)") \
	B(enable_oc, "enable-oc", "Enable OC (Renoir and up Only)") \
	B(disable_oc, "disable-oc", "Disable OC (Renoir and up Only)") \
	U(coall, 0, "set-coall", "All-core Curve Optimizer", "raw word", "raw word", 1, NULL, OPT_SIGNED_WORD, "All-core Curve Optimiser") \
	U(coper, 0, "set-coper", "Per-core Curve Optimizer", "raw word", "raw word", 1, NULL, OPT_SIGNED_WORD, "Per-core Curve Optimiser") \
	U(cogfx, 0, "set-cogfx", "iGPU Curve Optimizer", "raw word", "raw word", 1, NULL, OPT_SIGNED_WORD, "iGPU Curve Optimiser")

static const struct metric {
	const char *key, *unit, *label, *parameter;
	getter_fn get;
} metrics[] = {
	{"stapm_limit", "W", "STAPM LIMIT", "stapm-limit", get_stapm_limit},
	{"stapm_value", "W", "STAPM VALUE", "", get_stapm_value},
	{"fast_limit", "W", "PPT LIMIT FAST", "fast-limit", get_fast_limit},
	{"fast_value", "W", "PPT VALUE FAST", "", get_fast_value},
	{"slow_limit", "W", "PPT LIMIT SLOW", "slow-limit", get_slow_limit},
	{"slow_value", "W", "PPT VALUE SLOW", "", get_slow_value},
	{"stapm_time", "s", "StapmTimeConst", "stapm-time", get_stapm_time},
	{"slow_time", "s", "SlowPPTTimeConst", "slow-time", get_slow_time},
	{"apu_slow_limit", "W", "PPT LIMIT APU", "apu-slow-limit", get_apu_slow_limit},
	{"apu_slow_value", "W", "PPT VALUE APU", "", get_apu_slow_value},
	{"vrm_current", "A", "TDC LIMIT VDD", "vrm-current", get_vrm_current},
	{"vrm_current_value", "A", "TDC VALUE VDD", "", get_vrm_current_value},
	{"vrmsoc_current", "A", "TDC LIMIT SOC", "vrmsoc-current", get_vrmsoc_current},
	{"vrmsoc_current_value", "A", "TDC VALUE SOC", "", get_vrmsoc_current_value},
	{"vrmmax_current", "A", "EDC LIMIT VDD", "vrmmax-current", get_vrmmax_current},
	{"vrmmax_current_value", "A", "EDC VALUE VDD", "", get_vrmmax_current_value},
	{"vrmsocmax_current", "A", "EDC LIMIT SOC", "vrmsocmax-current", get_vrmsocmax_current},
	{"vrmsocmax_current_value", "A", "EDC VALUE SOC", "", get_vrmsocmax_current_value},
	{"tctl_temp", "degC", "THM LIMIT CORE", "tctl-temp", get_tctl_temp},
	{"tctl_temp_value", "degC", "THM VALUE CORE", "", get_tctl_temp_value},
	{"apu_skin_temp_limit", "degC", "STT LIMIT APU", "apu-skin-temp", get_apu_skin_temp_limit},
	{"apu_skin_temp_value", "degC", "STT VALUE APU", "", get_apu_skin_temp_value},
	{"dgpu_skin_temp_limit", "degC", "STT LIMIT dGPU", "dgpu-skin-temp", get_dgpu_skin_temp_limit},
	{"dgpu_skin_temp_value", "degC", "STT VALUE dGPU", "", get_dgpu_skin_temp_value},
	{"cclk_setpoint", "%", "CCLK Boost SETPOINT", "power-saving /", get_cclk_setpoint},
	{"cclk_busy_value", "%", "CCLK BUSY VALUE", "max-performance", get_cclk_busy_value},
	{"l3_temp", "degC", NULL, NULL, get_l3_temp},
	{"fclk", "MHz", NULL, NULL, get_fclk},
	{"soc_power", "W", NULL, NULL, get_soc_power},
	{"socket_power", "W", NULL, NULL, get_socket_power},
};

static const char *family_name(enum ryzen_family family)
{
	static const char *const names[] = {
		[FAM_RAVEN] = "Raven", [FAM_PICASSO] = "Picasso", [FAM_RENOIR] = "Renoir",
		[FAM_CEZANNE] = "Cezanne", [FAM_DALI] = "Dali", [FAM_LUCIENNE] = "Lucienne",
		[FAM_VANGOGH] = "Vangogh", [FAM_REMBRANDT] = "Rembrandt", [FAM_MENDOCINO] = "Mendocino",
		[FAM_PHOENIX] = "Phoenix Point", [FAM_HAWKPOINT] = "Hawk Point",
		[FAM_DRAGONRANGE] = "Dragon Range", [FAM_KRACKANPOINT] = "Krackan Point",
		[FAM_STRIXPOINT] = "Strix Point", [FAM_STRIXHALO] = "Strix Halo", [FAM_FIRERANGE] = "Fire Range",
	};
	return family >= 0 && (size_t)family < LENGTH(names) && names[family] ? names[family] : "Unknown";
}

static void show_info(ryzen_access ry, int bios, bool current)
{
	printf("CPU Family: %s\nSMU BIOS Interface Version: ", family_name(get_cpu_family(ry)));
	if (bios)
		printf("%d\n", bios);
	else
		puts("unavailable");
	puts("Version: v" VERSION " ");
	if (!current)
		return;
	printf("PM Table Version: %x\n", ry->table_ver);
	puts("|        Name         |   Value   |     Parameter      |");
	puts("|---------------------|-----------|--------------------|");
	for (size_t i = 0; i < LENGTH(metrics); ++i) {
		const struct metric *m = &metrics[i];
		if (m->label)
			printf("| %-19s | %9.3f | %-18s |\n", m->label,
			       ry->table_layout_known ? m->get(ry) : NAN, m->parameter);
	}
}

static void show_table_dump(ryzen_access ry, const float *before, bool current)
{
	const float *after = current ? get_table_values(ry) : NULL;
	const float *values = before ? before : after;
	if (!values)
		return;
	printf("PM Table Dump of Version: %x\n", ry->table_ver);
	puts(before ? "| Offset |    Data    |   Value   | After Adjust |" : "| Offset |    Data    |   Value   |");
	puts(before ? "|--------|------------|-----------|--------------|" : "|--------|------------|-----------|");
	for (size_t i = 0; i < ry->table_size / sizeof(*values); i++) {
		uint32_t bits;
		memcpy(&bits, &values[i], sizeof(bits));
		printf("| 0x%04zX | 0x%08" PRIX32 " | %9.3f |", i * sizeof(*values), bits, values[i]);
		if (before && after)
			printf(" %12.3f |", after[i]);
		else if (before)
			printf(" %12s |", "unavailable");
		putchar('\n');
	}
}

static bool selected(const struct setting *s)
{
	return s->arg.specified || s->enabled;
}

static int finish_output(int exit_code)
{
	if (fflush(stdout) != 0 || ferror(stdout)) {
		fputs("Unable to write stdout\n", stderr);
		if (exit_code < RYZENADJ_EXIT_ACCESS_ERROR)
			return RYZENADJ_EXIT_ACCESS_ERROR;
	}
	return exit_code;
}

static void emit_json(ryzen_access ry, int bios, int bios_rc, const struct setting *settings, size_t count,
                      const char *error, const char *table_state, int table_rc, int exit_code)
{
	bool current = strcmp(table_state, "current") == 0;
	bool decoded = current && ry && ry->table_layout_known;
	printf("{\n  \"json_schema_version\": 1,\n  \"process_id\": %d,\n", (int)getpid());
	printf("  \"library_version\": \"" VERSION "\",\n  \"exit_code\": %d,\n", exit_code);
	fputs("  \"error\": ", stdout);
	if (error)
		printf("\"%s\"", error);
	else
		fputs("null", stdout);
	fputs(",\n  \"cpu_family\": ", stdout);
	if (ry)
		printf("\"%s\"", family_name(get_cpu_family(ry)));
	else
		fputs("null", stdout);
	fputs(",\n  \"bios_if_version\": ", stdout);
	if (bios)
		printf("%d", bios);
	else
		fputs("null", stdout);
	fputs(",\n  \"bios_if_api_rc\": ", stdout);
	if (ry)
		printf("%d", bios_rc);
	else
		fputs("null", stdout);
	if (ry && ry->table_ver)
		printf(",\n  \"pm_table_version\": \"%x\"", ry->table_ver);
	else
		fputs(",\n  \"pm_table_version\": null", stdout);
	if (ry && ry->table_values)
		printf(",\n  \"pm_table_size\": %zu", ry->table_size);
	else
		fputs(",\n  \"pm_table_size\": null", stdout);
	printf(",\n  \"table_refresh\": {\"status\":\"%s\",\"api_rc\":", table_state);
	if (strcmp(table_state, "not_requested") == 0)
		fputs("null", stdout);
	else
		printf("%d", table_rc);
	printf(",\"schema_known\":%s},\n", current ? (decoded ? "true" : "false") : "null");

	fputs("  \"units\": {", stdout);
	for (size_t i = 0; i < LENGTH(metrics); i++)
		printf("%s\"%s\":\"%s\"", i ? "," : "", metrics[i].key, metrics[i].unit);
	fputs("},\n  \"per_core_units\": {\"power\":\"W\",\"voltage\":\"V\",\"temperature\":\"degC\",\"clock\":\"GHz\"},\n", stdout);
	fputs("  \"telemetry\": {", stdout);
	for (size_t i = 0; i < LENGTH(metrics); i++) {
		printf("%s\n    \"%s\": ", i ? "," : "", metrics[i].key);
		json_write_float(stdout, decoded ? metrics[i].get(ry) : NAN);
	}
	fputs("\n  },\n  \"per_core\": [", stdout);
	/* A telemetry slot is not a topology probe. Only emit slots whose
	 * layout and units have been validated for this family and table. */
	bool hawk_slots = decoded && ry->family == FAM_HAWKPOINT && ry->table_ver == 0x4C0009;
	for (int i = 0; hawk_slots && i < 8; i++) {
		printf("%s\n    {\"index\":%d,\"power\":", i ? "," : "", i);
		json_write_float(stdout, get_core_power(ry, i));
		fputs(",\"voltage\":", stdout);
		json_write_float(stdout, get_core_volt(ry, i));
		fputs(",\"temperature\":", stdout);
		json_write_float(stdout, get_core_temp(ry, i));
		fputs(",\"clock\":", stdout);
		json_write_float(stdout, get_core_clk(ry, i));
		putchar('}');
	}
	fputs("],\n  \"settings\": [", stdout);
	const char *sep = "";
	for (size_t i = 0; i < count; i++) {
		const struct setting *s = &settings[i];
		if (!selected(s))
			continue;
		printf("%s\n    {\"name\":\"%s\",\"parameter\":\"%s\",\"requested\":", sep, s->label, s->parameter);
		sep = ",";
		if (s->enable) {
			fputs("true,\"unit\":null,\"raw_requested\":null,\"raw_unit\":null", stdout);
		} else {
			printf("%.12g,\"unit\":\"%s\",\"raw_requested\":%" PRIu32 ",\"raw_unit\":\"%s\"",
			       settings_value(s->arg.value, s->divisor), s->unit, s->arg.value, s->raw_unit);
		}
		if (ry)
			printf(",\"smu_response\":\"%s\",\"api_rc\":%d", smu_response_text(s->rc), s->rc);
		else
			fputs(",\"smu_response\":\"NOT_ATTEMPTED\",\"api_rc\":null", stdout);
		fputs(",\"readback\":", stdout);
		json_write_float(stdout, ry ? s->readback : NAN);
		printf(",\"status\":\"%s\"}", adjust_status_str(ry ? s->status : ADJST_UNKNOWN));
	}
	fputs("]\n}\n", stdout);
}

/* Detect JSON intent even when an earlier option fails validation. Respect
 * short-option clusters: only i, h and J can precede another short flag. */
static bool wants_json(int argc, const char *const *argv)
{
	for (int i = 1; i < argc && strcmp(argv[i], "--") != 0; i++) {
		if (strcmp(argv[i], "--json") == 0 || strncmp(argv[i], "--json=", 7) == 0)
			return true;
		if (argv[i][0] == '-' && argv[i][1] != '-') {
			const char *p = argv[i] + 1;
			p += strspn(p, "ih");
			if (*p == 'J')
				return true;
		}
	}
	return false;
}

int main(int argc, const char **argv)
{
	static const char *const usage[] = {"ryzenadj [options]", NULL};
	int info = 0, dump = 0, json = 0, help = 0;
#define ID_U(ID, ...) IDX_##ID,
#define ID_B(ID, ...) IDX_##ID,
	enum { SETTINGS(ID_U, ID_B) };
#undef ID_U
#undef ID_B
#define VALUE_U(ID, SHORT, LONG, LABEL, RAW, UNIT, DIV, GET, FLAGS, HELP) \
	[IDX_##ID] = {LONG, #ID, LABEL, UNIT, RAW, DIV, set_##ID, NULL, GET},
#define VALUE_B(ID, LONG, HELP) \
	[IDX_##ID] = {.parameter = LONG, .name = #ID, .label = LONG, .divisor = 1, .enable = set_##ID},
	struct setting settings[] = { SETTINGS(VALUE_U, VALUE_B) };
#undef VALUE_U
#undef VALUE_B
#define OPT_U(ID, SHORT, LONG, LABEL, RAW, UNIT, DIV, GET, FLAGS, HELP) \
	OPT_U32(SHORT, LONG, &settings[IDX_##ID].arg, HELP, NULL, 0, FLAGS),
#define OPT_B(ID, LONG, HELP) OPT_BOOLEAN(0, LONG, &settings[IDX_##ID].enabled, HELP),
	struct argparse_option options[] = {
		OPT_BOOLEAN('h', "help", &help, "Show this help message and exit", NULL, 0, OPT_NONEG),
		OPT_GROUP("Options"),
		OPT_BOOLEAN('i', "info", &info, "Show information and power metrics after adjustment"),
		OPT_BOOLEAN('J', "json", &json, "Emit one JSON document"),
		OPT_BOOLEAN(0, "dump-table", &dump, "Show the raw power metric table before and after adjustment"),
		OPT_GROUP("Settings"),
		SETTINGS(OPT_U, OPT_B)
		OPT_END(),
	};
#undef OPT_U
#undef OPT_B
	bool json_intent = wants_json(argc, argv);
	struct argparse parser;
	argparse_init(&parser, options, usage, ARGPARSE_NON_OPTION_IS_INVALID);
	argparse_describe(&parser, "\n Ryzen Power Management adjust tool.",
	                  "\nWARNING: Use at your own risk!\nBy Jiaxun Yang <jiaxun.yang@flygoat.com>, Under LGPL.\nVersion: v" VERSION);
	int parse_rc = argparse_parse(&parser, argc, argv);
	bool have_settings = false;
	for (size_t i = 0; i < LENGTH(settings); ++i)
		have_settings |= selected(&settings[i]);

	const char *error = NULL;
	if (parse_rc < 0)
		error = "invalid arguments";
	else if (json && (dump || help))
		error = "--json cannot be combined with --dump-table or --help";
	else if (!help && !json && !info && !dump && !have_settings)
		error = "no operation requested";
	if (error) {
		fprintf(stderr, "%s\n", error);
		if (json || (parse_rc < 0 && json_intent))
			emit_json(NULL, 0, 0, NULL, 0, error, "not_requested", 0, RYZENADJ_EXIT_USAGE);
		else
			argparse_usage(&parser);
		return finish_output(RYZENADJ_EXIT_USAGE);
	}
	if (help) {
		argparse_usage(&parser);
		return finish_output(0);
	}
	int init_rc;
	ryzen_access ry = init_ryzenadj_with_status(&init_rc);
	if (!ry) {
		int exit_code = adjust_exit_code(init_rc, ADJST_UNKNOWN);
		fprintf(stderr, "Unable to init ryzenadj: %s\n", smu_response_text(init_rc));
		if (json)
			emit_json(NULL, 0, 0, settings, LENGTH(settings), smu_response_text(init_rc),
			          "not_requested", 0, exit_code);
		return finish_output(exit_code);
	}

	int exit_code = 0;
	int table_rc = 0;
	const char *table_state = "not_requested";
	bool need_readback = false;
	float *before = NULL;
	/* Retain a baseline for dump mode, or when info is requested alongside
	 * adjustments. It is never used to confirm an adjustment. */
	if ((dump || info) && have_settings && refresh_table(ry) == 0 && dump) {
		before = malloc(ry->table_size);
		if (before)
			memcpy(before, ry->table_values, ry->table_size);
		else {
			fprintf(stderr, "Unable to allocate the before-adjustment table\n");
			exit_code = RYZENADJ_EXIT_ACCESS_ERROR;
		}
	}
	for (size_t i = 0; i < LENGTH(settings); i++) {
		struct setting *s = &settings[i];
		if (!selected(s))
			continue;
		s->rc = s->enable ? s->enable(ry) : s->set(ry, s->arg.value);
		if (s->rc)
			fprintf(stderr, "set_%s: %s\n", s->name, smu_response_text(s->rc));
		else if (!json) {
			if (s->enable)
				printf("Successfully enable %s\n", s->name);
			else
				printf("Successfully set %s to %" PRIu32 "\n", s->name, s->arg.value);
		}
		need_readback |= !s->rc && s->get;
	}
	bool current = false;
	if (need_readback || json || info || dump) {
		table_rc = refresh_table(ry);
		current = table_rc == 0;
		table_state = current ? "current" : (ry->table_values ? "stale" : "unavailable");
		if (!current) {
			fprintf(stderr, "Unable to refresh power metric table: %s\n", smu_response_text(table_rc));
			int code = adjust_exit_code(table_rc, ADJST_UNKNOWN);
			if (code > exit_code)
				exit_code = code;
		} else if (!ry->table_layout_known && (info || (json && !have_settings))) {
			fprintf(stderr, "No verified PM table layout for %s, version %x\n",
			        family_name(get_cpu_family(ry)), ry->table_ver);
			if (exit_code < RYZENADJ_EXIT_UNSUPPORTED)
				exit_code = RYZENADJ_EXIT_UNSUPPORTED;
		}
	}
	for (size_t i = 0; i < LENGTH(settings); i++) {
		struct setting *s = &settings[i];
		if (!selected(s))
			continue;
		s->readback = current && ry->table_layout_known && !s->rc && s->get ? s->get(ry) : NAN;
		s->status = classify_adjust(s->rc, s->arg.value, s->divisor, s->readback, NAN);
		int code = adjust_exit_code(s->rc, s->status);
		if (code > exit_code)
			exit_code = code;
		if (!json && code == RYZENADJ_EXIT_MISMATCH)
			fprintf(stderr, "%s: requested %.12g %s, readback %.9g %s\n",
			        s->parameter, settings_value(s->arg.value, s->divisor), s->unit, s->readback, s->unit);
	}

	int bios = 0;
	int bios_rc = 0;
	if (json || info) {
		bios_rc = get_bios_if_ver_checked(ry, &bios);
		if (bios_rc) {
			fprintf(stderr, "Unable to read SMU BIOS Interface Version: %s\n", smu_response_text(bios_rc));
			int code = adjust_exit_code(bios_rc, ADJST_UNKNOWN);
			if (code > exit_code)
				exit_code = code;
		}
	}
	if (json)
		emit_json(ry, bios, bios_rc, settings, LENGTH(settings), NULL, table_state, table_rc, exit_code);
	else {
		if (dump)
			show_table_dump(ry, before, current);
		if (info)
			show_info(ry, bios, current);
	}
	free(before);
	cleanup_ryzenadj(ry);
	return finish_output(exit_code);
}
