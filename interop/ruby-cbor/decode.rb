# Reads lines "name hex" and prints "name <the value that the gem cbor decoded, in the neutral form>" or "name error <text>".
require "cbor"
require "json"

def neutral(value)
  case value
  when nil, true, false then value
  when Integer then {"int" => value.to_s}
  when Float then {"float" => [value].pack("G").unpack1("H*")}
  when String
    value.encoding == Encoding::BINARY ? {"bstr" => value.unpack1("H*")} : {"tstr" => value}
  when Array then {"array" => value.map { |v| neutral(v) }}
  when Hash then {"map" => value.map { |k, v| [neutral(k), neutral(v)] }}
  when CBOR::Tagged then {"tag" => value.tag.to_s, "value" => neutral(value.value)}
  when Time then {"time" => value.to_r.denominator == 1 ? value.to_i.to_s : value.to_f.to_s}
  when CBOR::Simple then value.value == 23 ? {"undefined" => true} : {"simple" => value.value}
  else {"unknown" => value.inspect}
  end
end

STDIN.each_line do |line|
  name, item = line.split
  begin
    puts "#{name} #{JSON.generate(neutral(CBOR.decode([item].pack('H*'))))}"
  rescue => error
    puts "#{name} error #{error.class}: #{error.message}"
  end
end
