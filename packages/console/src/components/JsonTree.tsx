import { useState } from "react";
import Box from "@mui/material/Box";
import Typography from "@mui/material/Typography";
import ChevronRightIcon from "@mui/icons-material/ChevronRight";
import ExpandMoreIcon from "@mui/icons-material/ExpandMore";

// Colour palette matching GitHub dark
const C = {
  key:     "#79C0FF",
  str:     "#A5D6FF",
  num:     "#F2CC60",
  bool:    "#FF7B72",
  null_:   "#8B949E",
  bracket: "#8B949E",
  comma:   "#8B949E",
};

interface NodeProps {
  value: unknown;
  depth?: number;
  defaultOpen?: boolean;
}

function Scalar({ value }: { value: unknown }) {
  if (value === null)
    return <span style={{ color: C.null_ }}>null</span>;
  if (typeof value === "boolean")
    return <span style={{ color: C.bool }}>{String(value)}</span>;
  if (typeof value === "number")
    return <span style={{ color: C.num }}>{String(value)}</span>;
  if (typeof value === "string")
    return <span style={{ color: C.str }}>"{value}"</span>;
  return <span style={{ color: C.null_ }}>{String(value)}</span>;
}

function JsonNode({ value, depth = 0, defaultOpen = true }: NodeProps) {
  const isArr = Array.isArray(value);
  const isObj = value !== null && typeof value === "object" && !isArr;
  const [open, setOpen] = useState(defaultOpen || depth < 2);

  if (!isArr && !isObj) return <Scalar value={value} />;

  const entries = isArr
    ? (value as unknown[]).map((v, i) => [String(i), v] as [string, unknown])
    : Object.entries(value as Record<string, unknown>);

  const openBracket  = isArr ? "[" : "{";
  const closeBracket = isArr ? "]" : "}";
  const summary      = isArr
    ? `Array(${entries.length})`
    : `{${entries.slice(0, 3).map(([k]) => k).join(", ")}${entries.length > 3 ? ", …" : ""}}`;

  return (
    <Box component="span" sx={{ display: "inline" }}>
      <Box
        component="span"
        onClick={() => setOpen((o) => !o)}
        sx={{ cursor: "pointer", userSelect: "none", display: "inline-flex", alignItems: "center", verticalAlign: "middle" }}
      >
        <Box component="span" sx={{ display: "inline-flex", alignItems: "center", color: C.bracket, fontSize: "0.7rem", mr: 0.25 }}>
          {open
            ? <ExpandMoreIcon sx={{ fontSize: "0.9rem" }} />
            : <ChevronRightIcon sx={{ fontSize: "0.9rem" }} />}
        </Box>
        {!open && (
          <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.bracket }}>
            {openBracket}
            <span style={{ color: "#8B949E", fontStyle: "italic", marginLeft: 4, marginRight: 4 }}>{summary}</span>
            {closeBracket}
          </Typography>
        )}
        {open && (
          <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.bracket }}>
            {openBracket}
          </Typography>
        )}
      </Box>

      {open && (
        <Box component="span" sx={{ display: "block", pl: `${(depth + 1) * 16}px` }}>
          {entries.map(([k, v], i) => (
            <Box key={k} component="span" sx={{ display: "block" }}>
              {!isArr && (
                <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.key }}>
                  "{k}"
                </Typography>
              )}
              {!isArr && (
                <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.bracket }}>
                  {": "}
                </Typography>
              )}
              <JsonNode value={v} depth={depth + 1} defaultOpen={depth < 1} />
              {i < entries.length - 1 && (
                <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.comma }}>,</Typography>
              )}
            </Box>
          ))}
        </Box>
      )}

      {open && (
        <Box component="span" sx={{ display: "block", pl: `${depth * 16}px` }}>
          <Typography component="span" sx={{ fontSize: "inherit", fontFamily: "inherit", color: C.bracket }}>
            {closeBracket}
          </Typography>
        </Box>
      )}
    </Box>
  );
}

interface Props {
  data: unknown;
}

export default function JsonTree({ data }: Props) {
  return (
    <Box sx={{
      fontFamily: '"JetBrains Mono", "Fira Code", ui-monospace, monospace',
      fontSize: "0.8rem",
      lineHeight: 1.75,
      color: "#E6EDF3",
      p: 2,
      overflowX: "auto",
    }}>
      <JsonNode value={data} depth={0} defaultOpen />
    </Box>
  );
}
