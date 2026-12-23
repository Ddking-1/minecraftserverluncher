"""Run a Go test through a temporary overlay, without writing to lite-server."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
service = here.parents[1] / 'lite-server'
virtual = service / 'newsletter_compatibility_test.go'
if virtual.exists() or not (service / 'content_test.go').is_file():
    raise SystemExit('Wrong snapshot or overlay target already exists; stop.')
with tempfile.TemporaryDirectory() as tmp:
    overlay = Path(tmp) / 'overlay.json'
    overlay.write_text(json.dumps({'Replace': {str(virtual): str(here / 'feed_test.go.txt')}}))
    result = subprocess.run(['go','test','-overlay='+str(overlay),'-count=1','-run','^TestNewsletterCompatibility$','-v','.'], cwd=service, env=dict(os.environ, GOPROXY='off', GOTOOLCHAIN='local'),stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    print(result.stdout.decode(errors='replace'))
    if b'=== RUN   TestNewsletterCompatibility' not in result.stdout:
        raise SystemExit('Probe did not run; not a test result.')
    raise SystemExit(result.returncode)
