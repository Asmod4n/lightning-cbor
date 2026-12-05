// Reads lines "name hex" and prints "name <the value that ciborium decoded, in the neutral form>" or
// "name error <text>".
use ciborium::value::Value;
use serde_json::json;
use std::io::BufRead;

fn hex_of_bytes(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{:02x}", b)).collect()
}

fn bytes_of_hex(hex: &str) -> Result<Vec<u8>, String> {
    if hex.len() % 2 != 0 || !hex.is_ascii() {
        return Err("the input is not hex".to_string());
    }
    (0..hex.len())
        .step_by(2)
        .map(|at| u8::from_str_radix(&hex[at..at + 2], 16).map_err(|e| e.to_string()))
        .collect()
}

fn neutral(value: &Value) -> serde_json::Value {
    match value {
        Value::Null => serde_json::Value::Null,
        Value::Bool(b) => json!(b),
        Value::Integer(i) => json!({"int": i128::from(*i).to_string()}),
        Value::Float(f) => json!({"float": hex_of_bytes(&f.to_be_bytes())}),
        Value::Bytes(b) => json!({"bstr": hex_of_bytes(b)}),
        Value::Text(t) => json!({"tstr": t}),
        Value::Array(a) => json!({"array": a.iter().map(neutral).collect::<Vec<_>>()}),
        Value::Map(m) => json!({"map": m.iter().map(|(k, v)| json!([neutral(k), neutral(v)])).collect::<Vec<_>>()}),
        Value::Tag(t, v) => json!({"tag": t.to_string(), "value": neutral(v)}),
        other => json!({"unknown": format!("{:?}", other)}),
    }
}

fn main() {
    for line in std::io::stdin().lock().lines() {
        let line = line.expect("stdin gives text");
        let mut words = line.split_whitespace();
        let (Some(name), Some(item)) = (words.next(), words.next()) else {
            continue;
        };
        let decoded = bytes_of_hex(item)
            .and_then(|bytes| ciborium::de::from_reader::<Value, _>(bytes.as_slice()).map_err(|e| format!("{:?}", e)));
        match decoded {
            Ok(value) => println!("{} {}", name, neutral(&value)),
            Err(text) => println!("{} error {}", name, text),
        }
    }
}
