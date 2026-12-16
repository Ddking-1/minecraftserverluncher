package api

import (
	"fmt"
	"sync"
	"testing"
	"time"
)

// newDirectSkinQueue builds a queue with no workers so tests can drive the
// result store directly and deterministically.
func newDirectSkinQueue(results map[string]*JobResult) *skinQueue {
	if results == nil {
		results = make(map[string]*JobResult)
	}
	return &skinQueue{
		jobs:    make(chan SkinJob, 1024),
		results: results,
	}
}

func finishedResult(id, status string, doneAt time.Time) *JobResult {
	return &JobResult{ID: id, AccountID: 1, Status: status, DoneAt: doneAt}
}

func TestSkinQueueRetentionTTLEvictions(t *testing.T) {
	now := time.Now()
	q := newDirectSkinQueue(map[string]*JobResult{
		"done-expired":   finishedResult("done-expired", "done", now.Add(-resultTTL-time.Minute)),
		"failed-expired": finishedResult("failed-expired", "failed", now.Add(-resultTTL-time.Minute)),
		"done-fresh":     finishedResult("done-fresh", "done", now),
		"queued-old":     {ID: "queued-old", Status: "queued", DoneAt: now.Add(-resultTTL - time.Hour)},
		"processing-old": {ID: "processing-old", Status: "processing", DoneAt: now.Add(-resultTTL - time.Hour)},
	})

	q.pruneLocked()

	for _, id := range []string{"done-expired", "failed-expired"} {
		if _, ok := q.results[id]; ok {
			t.Fatalf("expired result %q should have been evicted", id)
		}
	}
	for _, id := range []string{"done-fresh", "queued-old", "processing-old"} {
		if _, ok := q.results[id]; !ok {
			t.Fatalf("non-expired/non-terminal result %q should be kept", id)
		}
	}
	got := q.retentionStats()
	want := queueRetentionStats{Retained: 3, TTLEvictions: 2, CapacityEvictions: 0}
	if got != want {
		t.Fatalf("retentionStats() = %+v, want %+v", got, want)
	}
}

func TestSkinQueueRetentionCapacityEvictions(t *testing.T) {
	now := time.Now()
	results := make(map[string]*JobResult, maxJobResults+3)
	for i := 0; i < maxJobResults+3; i++ {
		id := fmt.Sprintf("done-%03d", i)
		results[id] = finishedResult(id, "done", now.Add(time.Duration(i)*time.Second))
	}
	q := newDirectSkinQueue(results)

	q.pruneLocked()

	if len(q.results) != maxJobResults {
		t.Fatalf("retained results = %d, want %d", len(q.results), maxJobResults)
	}
	for _, id := range []string{"done-000", "done-001", "done-002"} {
		if _, ok := q.results[id]; ok {
			t.Fatalf("oldest result %q should have been evicted", id)
		}
	}
	got := q.retentionStats()
	want := queueRetentionStats{Retained: maxJobResults, TTLEvictions: 0, CapacityEvictions: 3}
	if got != want {
		t.Fatalf("retentionStats() = %+v, want %+v", got, want)
	}
}

func TestSkinQueueEnqueueKeepsRetainedBound(t *testing.T) {
	now := time.Now()
	results := make(map[string]*JobResult, maxJobResults)
	for i := 0; i < maxJobResults; i++ {
		id := fmt.Sprintf("old-%03d", i)
		results[id] = finishedResult(id, "failed", now.Add(time.Duration(i)*time.Second))
	}
	q := newDirectSkinQueue(results)

	jobID, err := q.enqueue(7, "default", []byte("x"))
	if err != nil {
		t.Fatalf("enqueue: %v", err)
	}

	if len(q.results) != maxJobResults {
		t.Fatalf("retained results after enqueue = %d, want %d", len(q.results), maxJobResults)
	}
	if _, ok := q.results[jobID]; !ok {
		t.Fatal("new job result must be retained")
	}
	if _, ok := q.results["old-000"]; ok {
		t.Fatal("oldest finished result should have been evicted")
	}
	got := q.retentionStats()
	want := queueRetentionStats{Retained: maxJobResults, TTLEvictions: 0, CapacityEvictions: 1}
	if got != want {
		t.Fatalf("retentionStats() = %+v, want %+v", got, want)
	}
}

func TestSkinQueueRetentionStatsConcurrent(t *testing.T) {
	now := time.Now()
	results := make(map[string]*JobResult, maxJobResults)
	for i := 0; i < maxJobResults; i++ {
		id := fmt.Sprintf("done-%03d", i)
		results[id] = finishedResult(id, "done", now.Add(time.Duration(i)*time.Second))
	}
	q := newDirectSkinQueue(results)

	const workers = 16
	const perWorker = 8
	var wg sync.WaitGroup
	wg.Add(workers)
	for w := 0; w < workers; w++ {
		go func(w int) {
			defer wg.Done()
			for i := 0; i < perWorker; i++ {
				_, _ = q.enqueue(int64(w), "default", []byte("x"))
				_ = q.retentionStats()
			}
		}(w)
	}
	wg.Wait()

	got := q.retentionStats()
	if got.Retained > maxJobResults {
		t.Fatalf("retained results = %d, want <= %d", got.Retained, maxJobResults)
	}
	if got.CapacityEvictions != workers*perWorker {
		t.Fatalf("CapacityEvictions = %d, want %d", got.CapacityEvictions, workers*perWorker)
	}
	if got.TTLEvictions != 0 {
		t.Fatalf("TTLEvictions = %d, want 0", got.TTLEvictions)
	}
}
