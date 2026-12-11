/* core_test.c - host unit test of module_core.c (CUBIX K80, C21)
   SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include "module_core.h"

static int failures;
static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

#define IP(a, b, c, d) (((uint32_t)(a) << 24) | ((b) << 16) | ((c) << 8) | (d))
#define WAN IP(192, 168, 1, 50)   /* the module's Wi-Fi address */

int main(void)
{
	struct core_cfg c;
	struct core_cidr r;
	char out[512];

	core_defaults(&c);
	check("defaults: empty allow-list, so nothing gets in",
	      c.n_allow == 0 && core_drop_inbound(&c, 6, 443, IP(192, 168, 1, 10), WAN)
	      && core_drop_inbound(&c, 6, 22, IP(192, 168, 1, 10), WAN));
	check("defaults: forwards are HTTPS 443 and SSH 22 only",
	      c.n_fwd == 2 && c.fwd[0].ext_port == 443 && c.fwd[1].ext_port == 22);
	check("defaults validate", core_validate(&c) == 0);

	check("parse a.b.c.d/n", !core_parse_cidr("192.168.1.0/24", &r) && r.addr == IP(192, 168, 1, 0) && r.prefix == 24);
	check("parse a single address as /32", !core_parse_cidr("10.0.0.7", &r) && r.prefix == 32);
	check("reject host bits (10.0.0.5/24)", core_parse_cidr("10.0.0.5/24", &r) != 0);
	check("reject bad octet, prefix, garbage",
	      core_parse_cidr("256.1.1.1", &r) && core_parse_cidr("1.2.3.4/33", &r)
	      && core_parse_cidr("1.2.3", &r) && core_parse_cidr("1.2.3.4x", &r)
	      && core_parse_cidr("", &r) && core_parse_cidr("1..2.3", &r));

	check("allow-list set", !core_set_allow(&c, "192.168.1.0/24,10.9.8.7"));
	check("allowed: inside the /24 and the single address",
	      core_allowed(&c, IP(192, 168, 1, 77)) && core_allowed(&c, IP(10, 9, 8, 7)));
	check("not allowed: neighbouring networks and addresses",
	      !core_allowed(&c, IP(192, 168, 2, 1)) && !core_allowed(&c, IP(10, 9, 8, 6)));
	check("bad allow-list rejected and the old one kept",
	      core_set_allow(&c, "192.168.1.0/24,nonsense") != 0 && c.n_allow == 2);
	check("filter: forwarded port from an allowed client passes",
	      !core_drop_inbound(&c, 6, 443, IP(192, 168, 1, 77), WAN));
	check("filter: forwarded port from anyone else is dropped",
	      core_drop_inbound(&c, 6, 443, IP(192, 168, 9, 9), WAN) && core_drop_inbound(&c, 6, 22, IP(8, 8, 8, 8), WAN));
	check("filter: other ports and UDP are left to the NAT (replies to outbound flows)",
	      !core_drop_inbound(&c, 6, 51000, IP(8, 8, 8, 8), WAN) && !core_drop_inbound(&c, 17, 443, IP(8, 8, 8, 8), WAN));

	check("filter: anything from Wi-Fi addressed into 10.42.0.0/24 is dropped, even from an allowed client",
	      core_drop_inbound(&c, 6, 443, IP(192, 168, 1, 77), IP(10, 42, 0, 2))
	      && core_drop_inbound(&c, 6, 80, IP(192, 168, 1, 77), IP(10, 42, 0, 2))
	      && core_drop_inbound(&c, 17, 53, IP(192, 168, 1, 77), IP(10, 42, 0, 1))
	      && core_drop_inbound(&c, 1, 0, IP(192, 168, 1, 77), IP(10, 42, 0, 9)));
	check("forwards: 8443:443,2222:22 accepted", !core_set_forwards(&c, "8443:443,2222:22")
	      && c.n_fwd == 2 && c.fwd[0].ext_port == 8443 && c.fwd[1].int_port == 22);
	check("forwards: anything but HTTPS/SSH on the RP2350 refused (C19)",
	      core_set_forwards(&c, "80:80") && core_set_forwards(&c, "1883:1883") && c.n_fwd == 2);
	check("forwards: duplicates, port 0, too many refused",
	      core_set_forwards(&c, "443:443,443:22") && core_set_forwards(&c, "0:443")
	      && core_set_forwards(&c, "1:443,2:443,3:443,4:443,5:443"));
	check("filter follows the new forwards", core_drop_inbound(&c, 6, 8443, IP(1, 1, 1, 1), WAN)
	      && !core_drop_inbound(&c, 6, 443, IP(1, 1, 1, 1), WAN));

	check("console: wifi sets credentials", core_console(&c, "wifi Lab-Net correct-horse\n", out, sizeof(out)) == 1
	      && !strcmp(c.ssid, "Lab-Net") && !strcmp(c.pass, "correct-horse"));
	check("console: short password refused", core_console(&c, "wifi Lab-Net short", out, sizeof(out)) == -1
	      && !strcmp(c.pass, "correct-horse"));
	core_console(&c, "show", out, sizeof(out));
	check("console: show hides the password", !strstr(out, "correct-horse") && strstr(out, "Lab-Net")
	      && strstr(out, "192.168.1.0/24"));
	check("console: allow none empties the list", core_console(&c, "allow none", out, sizeof(out)) == 1 && c.n_allow == 0);
	check("console: save and reboot reported to the caller",
	      core_console(&c, "save", out, sizeof(out)) == 2 && core_console(&c, "reboot", out, sizeof(out)) == 3);
	check("console: unknown command is an error", core_console(&c, "telnet on", out, sizeof(out)) == -1);

	struct core_cfg bad = c;
	bad.fwd[0].int_port = 80;
	check("validate rejects a corrupted forward", core_validate(&bad) != 0);
	bad = c; bad.version = 99;
	check("validate rejects another version", core_validate(&bad) != 0);
	bad = c; memset(bad.ssid, 'x', sizeof(bad.ssid));
	check("validate rejects an unterminated SSID", core_validate(&bad) != 0);

	printf("%s (%d failure%s)\n", failures ? "FAILED" : "module core: all passed", failures,
	       failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
