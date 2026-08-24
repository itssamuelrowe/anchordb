import { useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import TextField from "@mui/material/TextField";
import Typography from "@mui/material/Typography";
import Divider from "@mui/material/Divider";
import Stack from "@mui/material/Stack";
import SaveIcon from "@mui/icons-material/SaveRounded";
import PageHeader from "../components/PageHeader";
import ResultPanel from "../components/ResultPanel";
import { client } from "../api";

const DEFAULT = `{
  "_id": "user:001",
  "name": "Alice",
  "age": 30,
  "score": 100
}`;

export default function InsertPage() {
  const [doc, setDoc]         = useState(DEFAULT);
  const [loading, setLoading] = useState(false);
  const [error, setError]     = useState<string | null>(null);
  const [result, setResult]   = useState<unknown>(null);

  const run = async () => {
    setLoading(true); setError(null); setResult(null);
    try {
      const parsed = JSON.parse(doc);
      const res = await client.insert(parsed);
      setResult(res.data);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  };

  return (
    <Box>
      <PageHeader
        title="Insert"
        description="Insert or replace a document. The _id field is required and acts as the primary key."
      />
      <Stack spacing={2}>
        <Box>
          <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
            Document
          </Typography>
          <TextField
            multiline minRows={8} maxRows={20} fullWidth
            value={doc} onChange={(e) => setDoc(e.target.value)}
            slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.8125rem", lineHeight: 1.7 } } }}
          />
        </Box>
        <Box>
          <Button variant="contained" startIcon={<SaveIcon />} onClick={run} disabled={loading}>
            Insert Document
          </Button>
        </Box>
      </Stack>
      {(loading || error || result !== null) && (
        <>
          <Divider sx={{ my: 3 }} />
          <ResultPanel loading={loading} error={error} data={result} label="Result" />
        </>
      )}
    </Box>
  );
}
