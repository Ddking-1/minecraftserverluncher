// Package geoip is the optional country lookup used to widen the join-ticket
// network check.
//
// It is optional on purpose. The binding itself works from the address prefix
// alone; the country only turns "a different /16" into "a different /16 in the
// same country", which is the difference between refusing a player whose
// carrier moved them and refusing a credential used from abroad. When no
// database file is configured the backend runs prefix-only and this package is
// never called.
//
// The data is DB-IP IP to City Lite, CC BY 4.0. It is not vendored into this
// repository: it is ~120 MB, stale within a month, and a database in git
// history is a database in git history forever. See docs/NETWORK_BINDING.md
// for the download and the required attribution.
package geoip

import (
	"net/netip"
	"path/filepath"
	"strings"

	"github.com/oschwald/maxminddb-golang/v2"
)

// Place is the coarse answer the network check needs. City is for diagnostics
// only: a city-level match is never a security decision, because the free
// database is approximate and mobile carriers routinely report the wrong one.
type Place struct {
	Country string
	City    string
}

// Locator looks an address up. Implementations must be safe for concurrent
// use, because every request may call it.
type Locator interface {
	Lookup(addr netip.Addr) Place
	// Name identifies the data source in logs and startup output.
	Name() string
}

// Open loads the MMDB file at path. An empty path means "not configured" and
// returns (nil, nil) so the caller can treat the feature as absent without
// checking for an error. A path that is set but unreadable is an error: a
// deployment that believes it has geo data and silently does not would make
// the network check behave differently than the operator expects.
func Open(path string) (Locator, error) {
	path = strings.TrimSpace(path)
	if path == "" {
		return nil, nil
	}
	db, err := maxminddb.Open(path)
	if err != nil {
		return nil, err
	}
	name := filepath.Base(path)
	return &reader{db: db, name: name}, nil
}

type reader struct {
	db   *maxminddb.Reader
	name string
}

// Close releases the mapped file. Lookups must not run concurrently with it,
// which is the server shutdown path.
func (r *reader) Close() error {
	if r == nil || r.db == nil {
		return nil
	}
	return r.db.Close()
}

func (r *reader) Name() string { return r.name }

// Lookup returns an empty Place for an address the database does not know,
// for an invalid address, and for any decode problem. An unknown country must
// never compare equal to anything, so the caller sees "" and the network check
// treats it as "no evidence".
func (r *reader) Lookup(addr netip.Addr) Place {
	if r == nil || r.db == nil || !addr.IsValid() {
		return Place{}
	}
	result := r.db.Lookup(addr)
	if !result.Found() {
		return Place{}
	}
	var record cityRecord
	if err := result.Decode(&record); err != nil {
		return Place{}
	}
	return Place{
		Country: strings.ToUpper(strings.TrimSpace(record.Country.ISOCode)),
		City:    strings.TrimSpace(record.City.Names["en"]),
	}
}

// cityRecord mirrors the DB-IP "IP to City Lite" schema, which is deliberately
// compatible with the GeoIP2 city schema so either file can be dropped in.
type cityRecord struct {
	Country struct {
		ISOCode string `maxminddb:"iso_code"`
	} `maxminddb:"country"`
	City struct {
		Names map[string]string `maxminddb:"names"`
	} `maxminddb:"city"`
}

// Disabled is a Locator that never has an answer. Useful in tests and as the
// server's default when no database is configured.
type Disabled struct{}

func (Disabled) Lookup(netip.Addr) Place { return Place{} }
func (Disabled) Name() string            { return "disabled" }
