static char typed_character(eadk_event_t event) {
  // The letter rows have holes where the keypad has no key.
  if(event>=eadk_event_lower_a && event<=eadk_event_lower_q)
    return 'a'+(event-eadk_event_lower_a);
  if(event>=eadk_event_lower_r && event<=eadk_event_lower_v)
    return 'r'+(event-eadk_event_lower_r);
  if(event>=eadk_event_lower_w && event<=eadk_event_lower_z)
    return 'w'+(event-eadk_event_lower_w);
  if(event>=eadk_event_upper_a && event<=eadk_event_upper_q)
    return 'A'+(event-eadk_event_upper_a);
  if(event>=eadk_event_upper_r && event<=eadk_event_upper_v)
    return 'R'+(event-eadk_event_upper_r);
  if(event>=eadk_event_upper_w && event<=eadk_event_upper_z)
    return 'W'+(event-eadk_event_upper_w);
  if(event>=eadk_event_one && event<=eadk_event_three)
    return '1'+(event-eadk_event_one);
  if(event>=eadk_event_four && event<=eadk_event_six)
    return '4'+(event-eadk_event_four);
  if(event>=eadk_event_seven && event<=eadk_event_nine)
    return '7'+(event-eadk_event_seven);
  switch(event) {
    case eadk_event_zero: return '0';
    case eadk_event_dot: return '.';
    case eadk_event_comma: return ',';
    case eadk_event_left_bracket: return '[';
    case eadk_event_right_bracket: return ']';
    case eadk_event_left_brace: return '{';
    case eadk_event_right_brace: return '}';
    case eadk_event_underscore: return '_';
    case eadk_event_equal: return '=';
    case eadk_event_lower: return '<';
    case eadk_event_greater: return '>';
    case eadk_event_colon: return ':';
    case eadk_event_semicolon: return ';';
    case eadk_event_double_quotes: return '"';
    case eadk_event_percent: return '%';
    case eadk_event_space: return ' ';
    case eadk_event_question: return '?';
    case eadk_event_exclamation: return '!';
    default: return 0;
  }
}

