// Writes each case of direction "read" with ciborium in its default configuration: "name hex", or
// "name cannot <reason>".
use ciborium::value::{Integer, Value};

fn hex_of_bytes(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{:02x}", b)).collect()
}

fn bytes_of_hex(hex: &str) -> Result<Vec<u8>, String> {
    if hex.len() % 2 != 0 || !hex.is_ascii() {
        return Err("the case holds no hex".to_string());
    }
    (0..hex.len())
        .step_by(2)
        .map(|at| u8::from_str_radix(&hex[at..at + 2], 16).map_err(|e| e.to_string()))
        .collect()
}

fn bits<const N: usize>(hex: &str) -> Result<[u8; N], String> {
    bytes_of_hex(hex)?.try_into().map_err(|_| "the float has another width".to_string())
}

fn text(content: &serde_json::Value) -> Result<&str, String> {
    content.as_str().ok_or_else(|| "the case holds no text here".to_string())
}

fn native(value: &serde_json::Value) -> Result<Value, String> {
    let object = match value {
        serde_json::Value::Null => return Ok(Value::Null),
        serde_json::Value::Bool(b) => return Ok(Value::Bool(*b)),
        serde_json::Value::Object(object) => object,
        _ => return Err("no form for this JSON value".to_string()),
    };
    let (kind, content) = object.iter().find(|(k, _)| *k != "value").ok_or("an object with no kind")?;
    match kind.as_str() {
        "int" => {
            let number: i128 = text(content)?.parse().map_err(|_| "no integer".to_string())?;
            Integer::try_from(number).map(Value::Integer).map_err(|_| "Integer does not hold this number".to_string())
        }
        "float16" => Ok(Value::Float(half::f16::from_be_bytes(bits(text(content)?)?).into())),
        "float32" => Ok(Value::Float(f32::from_be_bytes(bits(text(content)?)?).into())),
        "float64" => Ok(Value::Float(f64::from_be_bytes(bits(text(content)?)?))),
        "bstr" => Ok(Value::Bytes(bytes_of_hex(text(content)?)?)),
        "tstr" => Ok(Value::Text(text(content)?.to_string())),
        "array" => content.as_array().ok_or("no array")?.iter().map(native).collect::<Result<_, _>>().map(Value::Array),
        "map" => content
            .as_array()
            .ok_or("no list of pairs")?
            .iter()
            .map(|pair| Ok((native(&pair[0])?, native(&pair[1])?)))
            .collect::<Result<_, String>>()
            .map(Value::Map),
        "tag" => {
            let number: u64 = text(content)?.parse().map_err(|_| "no tag number".to_string())?;
            Ok(Value::Tag(number, Box::new(native(&object["value"])?)))
        }
        "undefined" => Err("Value has no variant for undefined".to_string()),
        "simple" => Err("Value has no variant for a simple value".to_string()),
        other => Err(format!("no form for {}", other)),
    }
}

fn main() {
    let path = std::env::args().nth(1).expect("the path of cases.json is the argument");
    let file = std::fs::File::open(path).expect("cases.json opens");
    let all: serde_json::Value = serde_json::from_reader(std::io::BufReader::new(file)).expect("cases.json is JSON");
    for case in all["cases"].as_array().expect("cases is a list") {
        if case["direction"] != "read" {
            continue;
        }
        let name = case["name"].as_str().expect("a case has a name");
        let written = native(&case["value"]).and_then(|value| {
            let mut item = Vec::new();
            ciborium::ser::into_writer(&value, &mut item).map_err(|e| format!("{:?}", e))?;
            Ok(item)
        });
        match written {
            Ok(item) => println!("{} {}", name, hex_of_bytes(&item)),
            Err(reason) => println!("{} cannot {}", name, reason),
        }
    }
}
