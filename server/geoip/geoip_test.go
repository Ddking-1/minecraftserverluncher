package geoip

import (
	"net/netip"
	"testing"
)

// The package only has to be trustworthy in two states: absent, and pointed at
// something that is not a database. The real lookup path needs a ~120 MB
// licensed data file, which must not be committed, so it is covered by the
// deployment check in docs/NETWORK_BINDING.md rather than a unit test.

func TestEmptyPathMeansNotConfigured(t *testing.T) {
	for _, path := range []string{"", "   "} {
		locator, err := Open(path)
		if err != nil {
			t.Fatalf("Open(%q) error = %v, want nil", path, err)
		}
		if locator != nil {
			t.Fatalf("Open(%q) = %v, want nil locator", path, locator)
		}
	}
}

func TestUnreadableDatabaseIsAnErrorNotASilentFallback(t *testing.T) {
	if _, err := Open("does-not-exist.mmdb"); err == nil {
		t.Fatal("Open(missing file) = nil error, want an error")
	}
}

func TestDisabledNeverHasAnAnswer(t *testing.T) {
	var locator Locator = Disabled{}
	if got := locator.Lookup(netip.MustParseAddr("81.2.69.142")); got != (Place{}) {
		t.Fatalf("Disabled.Lookup = %+v, want zero Place", got)
	}
	if locator.Name() != "disabled" {
		t.Fatalf("Disabled.Name = %q", locator.Name())
	}
}

func TestNilReaderIsSafe(t *testing.T) {
	var r *reader
	if err := r.Close(); err != nil {
		t.Fatalf("nil Close error = %v", err)
	}
	if got := r.Lookup(netip.MustParseAddr("81.2.69.142")); got != (Place{}) {
		t.Fatalf("nil Lookup = %+v", got)
	}
}
