package netloc

import (
	"net"
	"net/netip"
	"testing"
)

func mustAddr(t *testing.T, s string) netip.Addr {
	t.Helper()
	addr := Parse(s)
	if !addr.IsValid() {
		t.Fatalf("Parse(%q) is not a valid address", s)
	}
	return addr
}

func TestParseAcceptsTheShapesTheProxyAndHTTPStackProduce(t *testing.T) {
	cases := map[string]string{
		"81.2.69.142":         "81.2.69.142",
		"81.2.69.142:25565":   "81.2.69.142",
		"[2a01:4f8::1]:25565": "2a01:4f8::1",
		"2a01:4f8::1":         "2a01:4f8::1",
		"::ffff:81.2.69.142":  "81.2.69.142",
	}
	for in, want := range cases {
		if got := Parse(in).String(); got != want {
			t.Errorf("Parse(%q) = %q, want %q", in, got, want)
		}
	}
}

func TestParseRejectsWhatCannotIdentifyAClient(t *testing.T) {
	for _, in := range []string{"", "not-an-ip", "127.0.0.1", "::1", "0.0.0.0", "fe80::1", "ff02::1"} {
		if addr := Parse(in); addr.IsValid() {
			t.Errorf("Parse(%q) = %v, want invalid", in, addr)
		}
	}
}

func TestNormalizeAcceptsTheNetIPForm(t *testing.T) {
	if got := Normalize(net.ParseIP("81.2.69.142")).String(); got != "81.2.69.142" {
		t.Fatalf("Normalize = %q", got)
	}
	if addr := Normalize(nil); addr.IsValid() {
		t.Fatalf("Normalize(nil) = %v, want invalid", addr)
	}
}

func TestPrefixIsCoarseEnoughToNotBeALog(t *testing.T) {
	if got := PrefixString(mustAddr(t, "81.2.69.142")); got != "81.2.69.0/24" {
		t.Fatalf("IPv4 prefix = %q", got)
	}
	if got := PrefixString(mustAddr(t, "2a01:4f8:1:2:3:4:5:6")); got != "2a01:4f8:1:2::/64" {
		t.Fatalf("IPv6 prefix = %q", got)
	}
	if got := PrefixString(Parse("bad")); got != "" {
		t.Fatalf("invalid prefix = %q, want empty", got)
	}
}

func TestCompareLadder(t *testing.T) {
	base := mustAddr(t, "81.2.69.142")
	cases := []struct {
		other      string
		countryA   string
		countryB   string
		want       Level
		wantAllows bool
	}{
		{"81.2.69.142", "HU", "HU", Exact, true},
		{"81.2.69.200", "HU", "HU", SamePrefix, true},
		{"81.2.70.10", "HU", "HU", SameRegion, true},
		// A carrier reassignment within one country: allowed, but the caller
		// logs it because it is also what a stolen ticket nearby looks like.
		{"94.20.30.40", "HU", "HU", SameCountry, true},
		{"185.10.20.30", "HU", "DE", Different, false},
		{"185.10.20.30", "HU", "", Different, false},
	}
	for _, tc := range cases {
		got := Compare(base, mustAddr(t, tc.other), tc.countryA, tc.countryB)
		if got != tc.want {
			t.Errorf("Compare(%s, %s) = %v, want %v", base, tc.other, got, tc.want)
		}
		if got.AllowsJoin() != tc.wantAllows {
			t.Errorf("Compare(%s, %s).AllowsJoin() = %v, want %v",
				base, tc.other, got.AllowsJoin(), tc.wantAllows)
		}
	}
}

func TestCompareNeverTrustsAnUnknownSide(t *testing.T) {
	a := mustAddr(t, "81.2.69.142")
	if got := Compare(a, Parse("bad"), "HU", "HU"); got != Different {
		t.Fatalf("invalid peer level = %v, want Different", got)
	}
	if got := Compare(netip.Addr{}, netip.Addr{}, "", ""); got != Different {
		t.Fatalf("two invalid addresses = %v, want Different", got)
	}
	// Two unknown countries are not the same country.
	if got := Compare(mustAddr(t, "1.1.1.1"), mustAddr(t, "8.8.8.8"), "", ""); got != Different {
		t.Fatalf("unknown countries = %v, want Different", got)
	}
}

func TestComparePrefixRanksAStoredNetwork(t *testing.T) {
	stored := ParsePrefix("81.2.69.0/24")
	cases := []struct {
		presented string
		countryA  string
		countryB  string
		want      Level
	}{
		{"81.2.69.200", "HU", "HU", SamePrefix},
		{"81.2.70.10", "HU", "HU", SameRegion},
		{"94.20.30.40", "HU", "HU", SameCountry},
		{"185.10.20.30", "HU", "DE", Different},
	}
	for _, tc := range cases {
		got := ComparePrefix(stored, mustAddr(t, tc.presented), tc.countryA, tc.countryB)
		if got != tc.want {
			t.Errorf("ComparePrefix(%s, %s) = %v, want %v", stored, tc.presented, got, tc.want)
		}
	}
}

func TestComparePrefixNeverTrustsMissingData(t *testing.T) {
	if got := ComparePrefix(netip.Prefix{}, mustAddr(t, "81.2.69.142"), "HU", "HU"); got != Different {
		t.Fatalf("empty stored prefix = %v, want Different", got)
	}
	if got := ComparePrefix(ParsePrefix("81.2.69.0/24"), netip.Addr{}, "HU", "HU"); got != Different {
		t.Fatalf("invalid presented address = %v, want Different", got)
	}
	if got := ComparePrefix(ParsePrefix("2a01:4f8:1:2::/64"), mustAddr(t, "81.2.69.142"), "HU", "HU"); got >= SameRegion {
		t.Fatalf("v6 prefix vs v4 address = %v, want no stronger than SameCountry", got)
	}
}

func TestDifferentAddressFamiliesNeverMatch(t *testing.T) {
	v4 := mustAddr(t, "81.2.69.142")
	v6 := mustAddr(t, "2a01:4f8::1")
	if got := Compare(v4, v6, "HU", "HU"); got >= SameRegion {
		// A shared country is acceptable; a shared prefix or address is not.
		t.Fatalf("v4 vs v6 = %v, want no stronger than SameCountry", got)
	}
}
