import { useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import TextField from "@mui/material/TextField";
import Typography from "@mui/material/Typography";
import Divider from "@mui/material/Divider";
import Stack from "@mui/material/Stack";
import PlayArrowIcon from "@mui/icons-material/PlayArrowRounded";
import PageHeader from "../components/PageHeader";
import ResultPanel from "../components/ResultPanel";
import { client } from "../api";

const DEFAULT_FILTER = `{
  "_id": { "$gte": "user:", "$lt": "user;" }
}`;

const DEFAULT_PIPELINE = `[]`;

export default function QueryPage() {
  const [filter, setFilter]     = useState(DEFAULT_FILTER);
  const [pipeline, setPipeline] = useState(DEFAULT_PIPELINE);
  const [loading, setLoading]   = useState(false);
  const [error, setError]       = useState<string | null>(null);
  const [result, setResult]     = useState<unknown>(null);
  const [elapsed, setElapsed]   = useState<number | null>(null);

  const run = async () => {
    setLoading(true); setError(null); setResult(null); setElapsed(null);
    const t0 = performance.now();
    try {
      const f = JSON.parse(filter);
      const p = JSON.parse(pipeline);
      const res = await client.query({ filter: f, pipeline: p.length ? p : undefined });
      setResult(res.data);
      setElapsed(Math.round(performance.now() - t0));
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  };

  return (
    <Box>
      <PageHeader
        title="Query"
        description="Filter documents using MongoDB-style operators. Optionally chain aggregation pipeline stages."
      />

      <Stack spacing={2}>
        <Box>
          <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
            Filter
          </Typography>
          <TextField
            multiline minRows={5} maxRows={14} fullWidth
            value={filter} onChange={(e) => setFilter(e.target.value)}
            slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.8125rem", lineHeight: 1.7 } } }}
            placeholder='{ "_id": { "$gte": "a" } }'
          />
        </Box>

        <Box>
          <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
            Pipeline <Typography component="span" variant="caption" color="text.disabled">(optional)</Typography>
          </Typography>
          <TextField
            multiline minRows={3} maxRows={10} fullWidth
            value={pipeline} onChange={(e) => setPipeline(e.target.value)}
            slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.8125rem", lineHeight: 1.7 } } }}
            placeholder='[{ "$sort": { "field": "score", "ascending": false } }, { "$limit": 10 }]'
          />
        </Box>

        <Box sx={{ display: "flex", alignItems: "center", gap: 2 }}>
          <Button
            variant="contained" startIcon={<PlayArrowIcon />}
            onClick={run} disabled={loading}
          >
            Run Query
          </Button>
          {elapsed !== null && (
            <Typography variant="caption" color="text.secondary">
              {elapsed} ms
            </Typography>
          )}
        </Box>
      </Stack>

      {(loading || error || result !== null) && (
        <>
          <Divider sx={{ my: 3 }} />
          <ResultPanel loading={loading} error={error} data={result} label="Results" />
        </>
      )}
    </Box>
  );
}
