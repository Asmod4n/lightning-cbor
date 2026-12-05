# Writes each case of direction "read" with the gem cbor in its default configuration: "name hex", or "name cannot <reason>".
require "cbor"
require "json"

class Cannot < StandardError; end

# Ruby unpacks no half float, so the gem itself turns the bits into the Float.
HEAD_OF_A_HALF_FLOAT = "f9"

def native(value)
  return value if value.nil? || value == true || value == false
  kind, content = value.find { |k, _| k != "value" }
  case kind
  when "int" then Integer(content)
  when "float16" then CBOR.decode([HEAD_OF_A_HALF_FLOAT + content].pack("H*"))
  when "float32" then [content].pack("H*").unpack1("g")
  when "float64" then [content].pack("H*").unpack1("G")
  when "bstr" then [content].pack("H*")
  when "tstr" then content
  when "array" then content.map { |v| native(v) }
  when "map"
    raise Cannot, "a Hash holds each key once" if content.map(&:first).uniq.size != content.size
    content.to_h { |k, v| [native(k), native(v)] }
  when "tag" then CBOR::Tagged.new(Integer(content), native(value["value"]))
  when "undefined" then CBOR::Simple.new(23)
  when "simple" then CBOR::Simple.new(content)
  else raise Cannot, "no form for #{kind}"
  end
end

JSON.parse(File.read(ARGV[0]))["cases"].each do |c|
  next unless c["direction"] == "read"
  begin
    puts "#{c['name']} #{native(c['value']).to_cbor.unpack1('H*')}"
  rescue Cannot => reason
    puts "#{c['name']} cannot #{reason.message}"
  end
end
