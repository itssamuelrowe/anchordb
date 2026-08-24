import { useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import Typography from "@mui/material/Typography";
import Divider from "@mui/material/Divider";
import Alert from "@mui/material/Alert";
import CompressIcon from "@mui/icons-material/CompressRounded";
import PageHeader from "../components/PageHeader";
import { client } from "../api";

export default function CompactPage() {
  const [loading, setLoading] = useState(false);
  const [error, setError]     = useState<string | null>(null);
  const [done, setDone]       = useState(false);

  const run = async () => {
    setLoading(true); setError(null); setDone(false);
    try {
      await client.compact();
      setDone(true);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally { setLoading(false); }
  };

  return (
    <Box>
      <PageHeader
        title="Compact"
        description="Merge all SST segments into a single compacted segment. Reclaims space by discarding superseded values and tombstones."
      />

      <Box sx={{
        p: 3, border: "1px solid", borderColor: "divider",
        borderRadius: 2, bgcolor: "background.paper", maxWidth: 480,
      }}>
        <Typography variant="body2" color="text.secondary" sx={{ mb: 2.5 }}>
          Compaction is a blocking operation. Run it during a maintenance window or
          when write throughput is low. The engine remains readable during compaction.
        </Typography>
        <Button
          variant="contained"
          startIcon={<CompressIcon />}
          onClick={run}
          disabled={loading}
        >
          {loading ? "Compacting…" : "Run Compaction"}
        </Button>
      </Box>

      {(error || done) && <Divider sx={{ my: 3 }} />}
      {error && <Alert severity="error" sx={{ borderRadius: 2 }}>{error}</Alert>}
      {done  && <Alert severity="success" sx={{ borderRadius: 2 }}>Compaction completed successfully.</Alert>}
    </Box>
  );
}
