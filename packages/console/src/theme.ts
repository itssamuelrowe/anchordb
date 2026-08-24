import { createTheme } from "@mui/material/styles";

const theme = createTheme({
  palette: {
    mode: "dark",
    primary:    { main: "#4ADE80", light: "#86EFAC", dark: "#16A34A", contrastText: "#0A0F0A" },
    secondary:  { main: "#1E2A1E" },
    background: { default: "#0D1117", paper: "#161B22" },
    text:       { primary: "#E6EDF3", secondary: "#8B949E" },
    divider:    "#21262D",
    error:      { main: "#F85149" },
    success:    { main: "#3FB950" },
    warning:    { main: "#D29922" },
    info:       { main: "#58A6FF" },
  },
  typography: {
    fontFamily: '"Inter", "Helvetica Neue", Arial, sans-serif',
    h5:       { fontWeight: 600 },
    h6:       { fontWeight: 600 },
    body1:    { fontSize: "0.9375rem", lineHeight: 1.6 },
    body2:    { fontSize: "0.875rem",  lineHeight: 1.5, color: "#8B949E" },
    caption:  { fontSize: "0.75rem",  color: "#8B949E" },
    button:   { fontWeight: 600, textTransform: "none", letterSpacing: "0.01em" },
    overline: { fontWeight: 600, letterSpacing: "0.08em", fontSize: "0.6875rem" },
  },
  shape: { borderRadius: 6 },
  // eslint-disable-next-line @typescript-eslint/no-explicit-any
  shadows: Array(25).fill("none") as any,
  components: {
    MuiCssBaseline: {
      styleOverrides: {
        "html, body, #root": { height: "100%", margin: 0, padding: 0 },
        "*": { boxSizing: "border-box" },
        "::-webkit-scrollbar":       { width: 6, height: 6 },
        "::-webkit-scrollbar-track": { background: "transparent" },
        "::-webkit-scrollbar-thumb": { background: "#30363D", borderRadius: 3 },
        "::-webkit-scrollbar-thumb:hover": { background: "#484F58" },
      },
    },
    MuiButton: {
      styleOverrides: {
        root: { borderRadius: 6, padding: "5px 14px", boxShadow: "none", "&:hover": { boxShadow: "none" } },
        contained: { "&:hover": { boxShadow: "none" } },
        outlined: { borderColor: "#30363D", "&:hover": { borderColor: "#484F58", background: "rgba(255,255,255,0.04)" } },
      },
    },
    MuiPaper:   { styleOverrides: { root: { backgroundImage: "none", border: "1px solid #21262D" } } },
    MuiDivider: { styleOverrides: { root: { borderColor: "#21262D" } } },
    MuiChip: {
      styleOverrides: {
        root: { fontWeight: 500, fontSize: "0.72rem", height: 20, borderRadius: 4 },
      },
    },
    MuiTableCell: {
      styleOverrides: {
        head: {
          fontWeight: 600, fontSize: "0.72rem", textTransform: "uppercase",
          letterSpacing: "0.06em", color: "#8B949E",
          backgroundColor: "#161B22", borderBottom: "1px solid #21262D",
        },
        body: { fontSize: "0.8125rem", borderBottom: "1px solid #21262D", color: "#E6EDF3" },
      },
    },
    MuiTooltip: {
      styleOverrides: {
        tooltip: { backgroundColor: "#30363D", fontSize: "0.75rem", border: "1px solid #21262D" },
      },
    },
  },
});

export default theme;
